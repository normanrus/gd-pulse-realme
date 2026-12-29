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
import java.io.IOException
import java.io.OutputStream
import java.net.InetAddress
import java.net.ServerSocket
import java.net.Socket
import java.util.concurrent.atomic.AtomicBoolean

/**
 * TCP transport. Listens on port 38217 and pushes whatever the active
 * [BpmSource] published to [BpmBus]:
 *
 *     bpm=<int>;ts=<unix_ms>\n
 *
 * Mod-side protocol reference: see mod/src/PulseClient.cpp.
 */
class PulseBridgeService : Service() {

    private val running = AtomicBoolean(false)

    private var serverSocket: ServerSocket? = null
    private var acceptThread: Thread? = null
    private var broadcastThread: Thread? = null
    private var source: BpmSource? = null
    private val clients = mutableListOf<Socket>()
    private val clientsMu = Any()

    override fun onCreate() {
        super.onCreate()
        startForegroundCompat()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val requested = intent?.getStringExtra(EXTRA_SOURCE) ?: SOURCE_MANUAL
        val port = intent?.getIntExtra(EXTRA_PORT, DEFAULT_PORT) ?: DEFAULT_PORT
        val pollHz = intent?.getIntExtra(EXTRA_POLL_HZ, 2) ?: 2

        if (running.get()) {
            // Source switch while the service is already up.
            if (requested != activeSource) selectSource(requested, pollHz)
            return START_STICKY
        }
        running.set(true)

        startServer(port)
        selectSource(requested, pollHz)
        startBroadcastLoop()
        isRunning = true

        Log.i(TAG, "service started on port $port, source $requested")
        return START_STICKY
    }

    private fun selectSource(name: String, pollHz: Int) {
        source?.stop()
        val pollMs = (1000L / pollHz.coerceIn(1, 10)).coerceAtLeast(100L)
        source = when (name) {
            SOURCE_BLE -> BleHrSource(this)
            SOURCE_HEALTH_CONNECT -> HealthConnectSource(this, pollMs)
            else -> ManualSource()
        }
        activeSource = name
        source?.start()
        updateNotification()
    }

    override fun onDestroy() {
        running.set(false)
        source?.stop()
        source = null
        try {
            serverSocket?.close()
        } catch (_: IOException) {
        }
        acceptThread?.interrupt()
        broadcastThread?.interrupt()
        synchronized(clientsMu) {
            for (c in clients) try {
                c.close()
            } catch (_: IOException) {
            }
            clients.clear()
        }
        isRunning = false
        clientCount = 0
        super.onDestroy()
    }

    override fun onBind(intent: Intent?): IBinder? = null

    private fun startServer(port: Int) {
        try {
            serverSocket = ServerSocket(port, 8, InetAddress.getByName("0.0.0.0"))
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
                    Log.i(TAG, "client connected (${clientCount} total)")
                } catch (e: IOException) {
                    if (running.get()) Log.w(TAG, "accept failed: ${e.message}")
                    break
                }
            }
        }, "pulse-accept").apply { isDaemon = true; start() }
    }

    /**
     * Repeats the current value once a second even when it has not changed, so
     * the mod can tell "still 72 bpm" from "companion died".
     */
    private fun startBroadcastLoop() {
        broadcastThread = Thread({
            var lastSent = -1
            var lastSentAt = 0L
            while (running.get() && !Thread.currentThread().isInterrupted) {
                val bpm = BpmBus.bpm
                val now = System.currentTimeMillis()
                val changed = bpm != lastSent
                val heartbeatDue = now - lastSentAt > 1000L
                if (bpm > 0 && (changed || heartbeatDue)) {
                    val msg = "bpm=$bpm;ts=$now\n".toByteArray()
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
                                try {
                                    c.close()
                                } catch (_: IOException) {
                                }
                                clients.remove(c)
                            }
                            clientCount = clients.size
                        }
                    }
                    lastSent = bpm
                    lastSentAt = now
                }
                try {
                    Thread.sleep(250)
                } catch (_: InterruptedException) {
                    break
                }
            }
        }, "pulse-broadcast").apply { isDaemon = true; start() }
    }

    private fun startForegroundCompat() {
        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val ch = NotificationChannel(
                CHANNEL_ID, "pulse-bridge", NotificationManager.IMPORTANCE_LOW,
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
            this, 0, Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
        )
        val bpmText = if (BpmBus.bpm > 0) "${BpmBus.bpm} bpm" else "waiting for data"
        return Notification.Builder(this, CHANNEL_ID)
            .setContentTitle("pulse-bridge")
            .setContentText("$bpmText from ${BpmBus.sourceLabel} - $clientCount client(s)")
            .setSmallIcon(android.R.drawable.ic_menu_compass)
            .setContentIntent(pi)
            .setOngoing(true)
            .build()
    }

    private fun updateNotification() {
        if (!isRunning && !running.get()) return
        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        try {
            nm.notify(NOTIF_ID, buildNotification())
        } catch (_: Throwable) {
        }
    }

    companion object {
        private const val TAG = "pulse-bridge"
        private const val CHANNEL_ID = "pulse-bridge-running"
        private const val NOTIF_ID = 0x5055 // "PU" in ASCII - unique to this service

        const val DEFAULT_PORT = 38217
        const val EXTRA_PORT = "port"
        const val EXTRA_POLL_HZ = "pollHz"
        const val EXTRA_SOURCE = "source"
        const val SOURCE_BLE = "ble"
        const val SOURCE_HEALTH_CONNECT = "healthconnect"
        const val SOURCE_MANUAL = "manual"

        @Volatile var isRunning: Boolean = false; private set
        @Volatile var clientCount: Int = 0; private set
        @Volatile var activeSource: String = SOURCE_MANUAL; private set
    }
}
