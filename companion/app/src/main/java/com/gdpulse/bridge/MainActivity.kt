package com.gdpulse.bridge

import android.Manifest
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Color
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import androidx.core.app.ActivityCompat
import androidx.core.content.ContextCompat
import androidx.health.connect.client.HealthConnectClient
import androidx.health.connect.client.permission.HealthPermission
import androidx.health.connect.client.records.HeartRateRecord
import kotlinx.coroutines.runBlocking

/**
 * Status screen: shows whether Health Connect is available, whether the read
 * permission is granted and whether the bridge service runs, with a button to
 * fix each. The service is never started automatically: on Android 14+ a
 * foreground service of type `health` is killed on start unless the Health
 * Connect permission has already been granted.
 */
class MainActivity : Activity() {

    private lateinit var statusView: TextView
    private lateinit var startButton: Button
    private lateinit var permButton: Button

    private val handler = Handler(Looper.getMainLooper())
    private val refresh = object : Runnable {
        override fun run() {
            updateStatus()
            handler.postDelayed(this, 1000)
        }
    }

    private val hrPermission = HealthPermission.getReadPermission(HeartRateRecord::class)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(buildUi())

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU &&
            ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS)
            != PackageManager.PERMISSION_GRANTED
        ) {
            ActivityCompat.requestPermissions(
                this, arrayOf(Manifest.permission.POST_NOTIFICATIONS), REQ_NOTIFICATIONS
            )
        }
    }

    override fun onResume() {
        super.onResume()
        handler.post(refresh)
    }

    override fun onPause() {
        super.onPause()
        handler.removeCallbacks(refresh)
    }

    private fun buildUi(): View {
        val pad = (16 * resources.displayMetrics.density).toInt()

        val title = TextView(this).apply {
            text = "pulse-bridge"
            textSize = 24f
            setTextColor(Color.BLACK)
        }

        statusView = TextView(this).apply {
            textSize = 15f
            setTextColor(Color.DKGRAY)
            setPadding(0, pad, 0, pad)
        }

        permButton = Button(this).apply {
            text = "Grant heart-rate permission"
            setOnClickListener { requestHealthPermission() }
        }

        startButton = Button(this).apply {
            text = "Start service"
            setOnClickListener { toggleService() }
        }

        val hint = TextView(this).apply {
            text = "On the PC run:\n\nadb reverse tcp:38217 tcp:38217\n\n" +
                "That maps this phone's port 38217 onto 127.0.0.1:38217 on the PC, " +
                "which is where the Geode mod connects."
            textSize = 13f
            setTextColor(Color.GRAY)
            setPadding(0, pad, 0, 0)
        }

        return LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.TOP
            setPadding(pad, pad * 2, pad, pad)
            addView(title)
            addView(statusView)
            addView(permButton)
            addView(startButton)
            addView(hint)
        }
    }

    private fun healthConnectAvailable(): Boolean =
        HealthConnectClient.getSdkStatus(this) == HealthConnectClient.SDK_AVAILABLE

    private fun hasHealthPermission(): Boolean = try {
        val client = HealthConnectClient.getOrCreate(this)
        runBlocking {
            client.permissionController.getGrantedPermissions().contains(hrPermission)
        }
    } catch (_: Throwable) {
        false
    }

    private fun updateStatus() {
        val hcOk = healthConnectAvailable()
        val permOk = hcOk && hasHealthPermission()
        val running = PulseBridgeService.isRunning
        val bpm = PulseBridgeService.lastBpm
        val clients = PulseBridgeService.clientCount

        statusView.text = buildString {
            appendLine(if (hcOk) "OK - Health Connect installed" else "MISSING - Health Connect not installed")
            appendLine(if (permOk) "OK - heart rate permission granted" else "MISSING - heart rate permission")
            appendLine(if (running) "OK - service listening on port 38217" else "STOPPED - service not running")
            if (running) {
                appendLine()
                appendLine("Last reading: " + if (bpm > 0) "$bpm bpm" else "none yet")
                appendLine("Connected clients: $clients")
            }
        }

        permButton.visibility = if (permOk) View.GONE else View.VISIBLE
        permButton.text = if (hcOk) "Grant heart-rate permission" else "Install Health Connect"
        startButton.text = if (running) "Stop service" else "Start service"
        startButton.isEnabled = permOk || running
    }

    private fun requestHealthPermission() {
        if (!healthConnectAvailable()) {
            startActivity(
                Intent(
                    Intent.ACTION_VIEW,
                    Uri.parse("https://play.google.com/store/apps/details?id=com.google.android.apps.healthdata")
                )
            )
            return
        }
        // Health Connect permissions are not Android runtime permissions, so
        // requestPermissions() silently does nothing for them; they have to be
        // granted inside Health Connect itself.
        startActivity(Intent(HealthConnectClient.ACTION_HEALTH_CONNECT_SETTINGS))
    }

    private fun toggleService() {
        val intent = Intent(this, PulseBridgeService::class.java)
        if (PulseBridgeService.isRunning) {
            stopService(intent)
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            startForegroundService(intent)
        } else {
            startService(intent)
        }
        handler.postDelayed({ updateStatus() }, 300)
    }

    companion object {
        private const val REQ_NOTIFICATIONS = 1002
    }
}
