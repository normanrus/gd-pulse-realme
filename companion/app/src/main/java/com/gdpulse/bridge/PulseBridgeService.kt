package com.gdpulse.bridge

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import android.util.Log
import androidx.health.connect.client.HealthConnectClient
import androidx.health.connect.client.records.HeartRateRecord
import androidx.health.connect.client.request.ReadRecordsRequest
import androidx.health.connect.client.time.TimeRangeFilter
import kotlinx.coroutines.runBlocking
import java.io.IOException
import java.io.OutputStream
import java.net.InetAddress
import java.net.ServerSocket
import java.net.Socket
import java.time.Instant
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicInteger

/**
 * Foreground service that:
 *  1) Reads the latest heart-rate sample from Health Connect every pollHz seconds.
 *  2) Opens a TCP server on 0.0.0.0:38217.
 *  3) Sends one line per sample to each connected client:
 *        bpm=<int>;ts=<unix_ms>\n
 *
 * Mod-side protocol reference: see mod/src/PulseClient.cpp.
 */
class PulseBridgeService : Service() {

    private val running = AtomicBoolean(false)
    private val latestBpm = AtomicInteger(-1)

    private var serverSocket: ServerSocket? = null
    private var acceptThread: Thread? = null
    private var pollThread: Thread? = null
    private var broadcastThread: Thread? = null
    private val clients = mutableListOf<Socket>()
    private val clientsMu = Any()

    private val executor = Executors.newSingleThreadExecutor()

    override fun onCreate() {
        super.onCreate()
        startForegroundCompat()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (running.get()) return START_STICKY
        running.set(true)

        val port = intent?.getIntExtra(EXTRA_PORT, 38217) ?: 38217
        val pollHz = intent?.getIntExtra(EXTRA_POLL_HZ, 2) ?: 2
        val pollMs = (1000L / pollHz.coerceIn(1, 10)).coerceAtLeast(100L)

        startServer(port)
        startPollLoop(pollMs)
        startBroadcastLoop()
        isRunning = true

        Log.i(TAG, "service started on port $port, poll $pollHz Hz")
        return START_STICKY
    }

    override fun onDestroy() {
        running.set(false)
        isRunning = false
        lastBpm = -1
        clientCount = 0
        try { serverSocket?.close() } catch (_: IOException) {}
        acceptThread?.interrupt()
        pollThread?.interrupt()
        broadcastThread?.interrupt()
        synchronized(clientsMu) {
            for (c in clients) try { c.close() } catch (_: IOException) {}
            clients.clear()
        }
        executor.shutdownNow()
        super.onDestroy()
    }

    override fun onBind(intent: Intent?): IBinder? = null

    // ------------------------------------------------------------------
    // TCP server
    // ------------------------------------------------------------------

    private fun startServer(port: Int) {
        try {
            val sock = ServerSocket(port, 8, InetAddress.getByName("0.0.0.0"))
            serverSocket = sock
        } catch (e: IOException) {
            Log.e(TAG, "could not bind port $port: ${e.message}")
            stopSelf()
            return
        }
        acceptThread = Thread({
            val sock = serverSocket ?: return@Thread
            while (running.get() && !Thread.currentThread().isInterrupted) {
                try {
                    val client = sock.accept()
                    synchronized(clientsMu) { clients.add(client) }
                    clientCount = clients.size
                    updateNotification()
                } catch (e: IOException) {
                    if (running.get()) Log.w(TAG, "accept failed: ${e.message}")
                    break
                }
            }
        }, "pulse-accept").apply { isDaemon = true; start() }
    }

    // ------------------------------------------------------------------
    // HR polling
    // ------------------------------------------------------------------

    private fun startPollLoop(pollMs: Long) {
        pollThread = Thread({
            while (running.get() && !Thread.currentThread().isInterrupted) {
                try {
                    val client = HealthConnectClient.getOrCreate(this@PulseBridgeService)
                    val now = Instant.now()
                    // Reified type parameter — the readRecords<HeartRateRecord>() builder
                    // needs `limit` which the 1.1.0-alpha07 API exposes differently.
                    val resp = runBlocking {
                        client.readRecords(
                            ReadRecordsRequest(
                                recordType = HeartRateRecord::class,
                                timeRangeFilter = TimeRangeFilter.before(now),
                                ascendingOrder = false,
                            )
                        )
                    }
                    val rec = resp.records.firstOrNull()
                    if (rec != null) {
                        val sample = rec.samples.maxByOrNull { it.time } ?: rec.samples.first()
                        val bpm = sample.beatsPerMinute.toInt()
                        if (bpm in 20..260) {
                            latestBpm.set(bpm)
                            lastBpm = bpm
                            updateNotification()
                        }
                    }
                } catch (e: Throwable) {
                    Log.w(TAG, "Health Connect read failed: ${e.message}")
                }
                try { Thread.sleep(pollMs) } catch (_: InterruptedException) { break }
            }
        }, "pulse-poll").apply { isDaemon = true; start() }
    }

    // ------------------------------------------------------------------
    // Broadcast
    // ------------------------------------------------------------------

    private fun startBroadcastLoop() {
        broadcastThread = Thread({
            var lastSent = -1
            while (running.get() && !Thread.currentThread().isInterrupted) {
                val bpm = latestBpm.get()
                if (bpm != lastSent && bpm > 0) {
                    val msg = "bpm=$bpm;ts=${System.currentTimeMillis()}\n".toByteArray()
                    val dead = mutableListOf<Socket>()
                    synchronized(clientsMu) {
                        for (c in clients) {
                            try {
                                val out: OutputStream = c.getOutputStream()
                                out.write(msg)
                                out.flush()
                            } catch (_: IOException) {
                                dead.add(c)
                            }
                        }
                        if (dead.isNotEmpty()) {
                            for (c in dead) {
                                try { c.close() } catch (_: IOException) {}
                                clients.remove(c)
                            }
                            clientCount = clients.size
                        }
                    }
                    lastSent = bpm
                }
                try { Thread.sleep(500) } catch (_: InterruptedException) { break }
            }
        }, "pulse-broadcast").apply { isDaemon = true; start() }
    }

    // ------------------------------------------------------------------
    // Foreground notification
    // ------------------------------------------------------------------

    private fun startForegroundCompat() {
        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val ch = NotificationChannel(
                CHANNEL_ID,
                "pulse-bridge",
                NotificationManager.IMPORTANCE_LOW,
            ).apply { description = "Heart rate forwarding service" }
            nm.createNotificationChannel(ch)
        }

        val notif = buildNotification()
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            startForeground(NOTIF_ID, notif, ServiceInfo.FOREGROUND_SERVICE_TYPE_HEALTH)
        } else {
            startForeground(NOTIF_ID, notif)
        }
    }

    private fun buildNotification(): Notification {
        val pi = PendingIntent.getActivity(
            this, 0,
            Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
        )
        val bpmText = if (lastBpm > 0) "$lastBpm bpm" else "waiting for data"
        return Notification.Builder(this, CHANNEL_ID)
            .setContentTitle("pulse-bridge")
            .setContentText("$bpmText - $clientCount client(s) on port 38217")
            .setSmallIcon(android.R.drawable.ic_menu_compass)
            .setContentIntent(pi)
            .setOngoing(true)
            .build()
    }

    private fun updateNotification() {
        if (!isRunning) return
        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        nm.notify(NOTIF_ID, buildNotification())
    }

    companion object {
        private const val TAG = "pulse-bridge"
        private const val CHANNEL_ID = "pulse-bridge-running"
        private const val NOTIF_ID = 0x5055 // "PU" in ASCII — unique to this service
        const val EXTRA_PORT = "port"
        const val EXTRA_POLL_HZ = "pollHz"

        // Read by MainActivity to render the status screen.
        @Volatile var isRunning: Boolean = false; private set
        @Volatile var lastBpm: Int = -1; private set
        @Volatile var clientCount: Int = 0; private set
    }
}
