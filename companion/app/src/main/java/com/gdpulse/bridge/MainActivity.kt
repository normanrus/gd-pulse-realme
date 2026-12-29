package com.gdpulse.bridge

import android.Manifest
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import androidx.core.app.ActivityCompat
import androidx.core.content.ContextCompat
import androidx.health.connect.client.HealthConnectClient
import androidx.health.connect.client.PermissionController
import androidx.health.connect.client.permission.HealthPermission
import androidx.health.connect.client.records.HeartRateRecord

/**
 * Minimal launcher: shows two buttons — "Start service" and "Stop service".
 * On first launch, also requests Health Connect permission for heart-rate read.
 */
class MainActivity : Activity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        // 1) Verify Health Connect is installed.
        val status = HealthConnectClient.getSdkStatus(this)
        if (status != HealthConnectClient.SDK_AVAILABLE) {
            // Direct the user to install Health Connect.
            val play = Intent(Intent.ACTION_VIEW).apply {
                data = android.net.Uri.parse(
                    "https://play.google.com/store/apps/details?id=com.google.android.apps.healthdata"
                )
            }
            startActivity(play)
            finish()
            return
        }

        // 2) Request Health Connect permissions.
        val permSet = setOf(
            HealthPermission.createReadPermission(HeartRateRecord::class),
        )
        val perms = permSet.filter {
            ContextCompat.checkSelfPermission(this, it) != PackageManager.PERMISSION_GRANTED
        }
        if (perms.isNotEmpty()) {
            val controller = PermissionController.createRequestPermissionResultContract()
            val launcher = registerForActivityResult(controller) { /* user can still start service */ }
            launcher.launch(permSet)
        }

        // 3) Request POST_NOTIFICATIONS for Android 13+.
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            if (ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS)
                != PackageManager.PERMISSION_GRANTED
            ) {
                ActivityCompat.requestPermissions(
                    this,
                    arrayOf(Manifest.permission.POST_NOTIFICATIONS),
                    1,
                )
            }
        }

        // 4) Auto-start the service (foreground service must be started explicitly).
        val intent = Intent(this, PulseBridgeService::class.java)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            startForegroundService(intent)
        } else {
            startService(intent)
        }

        finish()
    }
}
