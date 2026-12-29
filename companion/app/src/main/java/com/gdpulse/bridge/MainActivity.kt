package com.gdpulse.bridge

import android.Manifest
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import androidx.core.app.ActivityCompat
import androidx.core.content.ContextCompat
import androidx.health.connect.client.HealthConnectClient

/**
 * Minimal launcher: requests Health Connect read permission and POST_NOTIFICATIONS
 * (Android 13+), then starts the foreground service and finishes.
 *
 * The TCP/HR forwarding is handled entirely by PulseBridgeService.
 */
class MainActivity : Activity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        // 1) Verify Health Connect is installed.
        val status = HealthConnectClient.getSdkStatus(this)
        if (status != HealthConnectClient.SDK_AVAILABLE) {
            val play = Intent(Intent.ACTION_VIEW).apply {
                data = Uri.parse(
                    "https://play.google.com/store/apps/details?id=com.google.android.apps.healthdata"
                )
            }
            startActivity(play)
            finish()
            return
        }

        // 2) Request Health Connect permission to read heart-rate.
        //    Use the raw permission string (works across all Health Connect API versions,
        //    including the early 1.1.0-alpha07 we depend on).
        val hrPerm = "androidx.health.connect.client.permission.READ_HEART_RATE"
        if (ContextCompat.checkSelfPermission(this, hrPerm) != PackageManager.PERMISSION_GRANTED) {
            ActivityCompat.requestPermissions(this, arrayOf(hrPerm), REQ_HEALTH_CONNECT)
        }

        // 3) Request POST_NOTIFICATIONS for Android 13+.
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            if (ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS)
                != PackageManager.PERMISSION_GRANTED
            ) {
                ActivityCompat.requestPermissions(
                    this,
                    arrayOf(Manifest.permission.POST_NOTIFICATIONS),
                    REQ_POST_NOTIFICATIONS,
                )
            }
        }

        // 4) Auto-start the foreground service.
        val intent = Intent(this, PulseBridgeService::class.java)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            startForegroundService(intent)
        } else {
            startService(intent)
        }

        finish()
    }

    companion object {
        private const val REQ_HEALTH_CONNECT = 1001
        private const val REQ_POST_NOTIFICATIONS = 1002
    }
}
