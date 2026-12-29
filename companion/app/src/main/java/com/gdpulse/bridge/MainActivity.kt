package com.gdpulse.bridge

import android.Manifest
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Color
import android.graphics.Typeface
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.TextView
import androidx.core.app.ActivityCompat
import androidx.core.content.ContextCompat
import androidx.health.connect.client.HealthConnectClient

/**
 * Single screen: big live BPM, the source that feeds it, and the transport
 * state. Sources are tried in the order a user is likely to succeed with:
 * the watch over BLE, then Health Connect, then a manual slider for testing.
 */
class MainActivity : Activity() {

    private lateinit var bpmView: TextView
    private lateinit var sourceView: TextView
    private lateinit var statusView: TextView
    private lateinit var scanView: TextView
    private lateinit var scanBox: LinearLayout
    private lateinit var manualBox: LinearLayout
    private lateinit var manualLabel: TextView
    private lateinit var manualSlider: SeekBar
    private lateinit var startButton: Button
    private lateinit var hcButton: Button
    private lateinit var bleButton: Button
    private lateinit var manualButton: Button

    private val handler = Handler(Looper.getMainLooper())
    private val manual = ManualSource()
    private val diagnostics = BleDiagnostics(this)
    private var selectedSource = PulseBridgeService.SOURCE_BLE

    private val refresh = object : Runnable {
        override fun run() {
            update()
            handler.postDelayed(this, 500)
        }
    }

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
        requestBlePermissionsIfNeeded()
    }

    override fun onResume() {
        super.onResume()
        handler.post(refresh)
    }

    override fun onPause() {
        super.onPause()
        handler.removeCallbacks(refresh)
    }

    private fun dp(v: Int) = (v * resources.displayMetrics.density).toInt()

    private fun buildUi(): View {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(16), dp(24), dp(16), dp(16))
        }

        root.addView(TextView(this).apply {
            text = "pulse-bridge"
            textSize = 20f
            setTextColor(Color.BLACK)
        })

        bpmView = TextView(this).apply {
            text = "--"
            textSize = 64f
            typeface = Typeface.DEFAULT_BOLD
            setTextColor(Color.parseColor("#C2185B"))
            gravity = Gravity.CENTER_HORIZONTAL
            setPadding(0, dp(8), 0, 0)
        }
        root.addView(bpmView)

        sourceView = TextView(this).apply {
            textSize = 14f
            setTextColor(Color.DKGRAY)
            gravity = Gravity.CENTER_HORIZONTAL
        }
        root.addView(sourceView)

        val sources = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(12), 0, dp(8))
        }
        bleButton = sourceButton("Watch (BLE)") { selectSource(PulseBridgeService.SOURCE_BLE) }
        hcButton = sourceButton("Health Connect") { selectSource(PulseBridgeService.SOURCE_HEALTH_CONNECT) }
        manualButton = sourceButton("Manual") { selectSource(PulseBridgeService.SOURCE_MANUAL) }
        sources.addView(bleButton, weight())
        sources.addView(hcButton, weight())
        sources.addView(manualButton, weight())
        root.addView(sources)

        manualBox = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            visibility = View.GONE
        }
        manualLabel = TextView(this).apply {
            text = "Manual value: 90 bpm"
            textSize = 14f
            setTextColor(Color.DKGRAY)
        }
        manualSlider = SeekBar(this).apply {
            max = 160
            progress = 50
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(sb: SeekBar?, value: Int, fromUser: Boolean) {
                    val bpm = 40 + value
                    manualLabel.text = "Manual value: $bpm bpm"
                    manual.set(bpm)
                }

                override fun onStartTrackingTouch(sb: SeekBar?) = Unit
                override fun onStopTrackingTouch(sb: SeekBar?) = Unit
            })
        }
        manualBox.addView(manualLabel)
        manualBox.addView(manualSlider)
        root.addView(manualBox)

        startButton = Button(this).apply {
            text = "Start service"
            setOnClickListener { toggleService() }
        }
        root.addView(startButton)

        statusView = TextView(this).apply {
            textSize = 13f
            setTextColor(Color.DKGRAY)
            setPadding(0, dp(12), 0, dp(8))
        }
        root.addView(statusView)

        root.addView(Button(this).apply {
            text = "Scan nearby Bluetooth devices"
            setOnClickListener { runDiagnostics() }
        })

        scanBox = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
        }
        root.addView(scanBox)

        scanView = TextView(this).apply {
            textSize = 12f
            setTextColor(Color.GRAY)
            setPadding(0, dp(8), 0, 0)
        }
        root.addView(scanView)

        root.addView(TextView(this).apply {
            text = "On the PC run: adb reverse tcp:38217 tcp:38217\n" +
                "Then the mod sees 127.0.0.1:38217."
            textSize = 12f
            setTextColor(Color.GRAY)
            setPadding(0, dp(12), 0, 0)
        })

        return ScrollView(this).apply { addView(root) }
    }

    private fun weight() = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)

    private fun sourceButton(text: String, onClick: () -> Unit) = Button(this).apply {
        this.text = text
        textSize = 12f
        setOnClickListener { onClick() }
    }

    private fun selectSource(source: String) {
        selectedSource = source
        if (source == PulseBridgeService.SOURCE_BLE) requestBlePermissionsIfNeeded()

        if (PulseBridgeService.isRunning) {
            val intent = Intent(this, PulseBridgeService::class.java)
                .putExtra(PulseBridgeService.EXTRA_SOURCE, source)
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) startForegroundService(intent)
            else startService(intent)
        }
        update()
    }

    private fun toggleService() {
        val intent = Intent(this, PulseBridgeService::class.java)
            .putExtra(PulseBridgeService.EXTRA_SOURCE, selectedSource)
        if (PulseBridgeService.isRunning) {
            stopService(intent)
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            startForegroundService(intent)
        } else {
            startService(intent)
        }
        handler.postDelayed({ update() }, 300)
    }

    private fun requestBlePermissionsIfNeeded() {
        val missing = BleHrSource.requiredPermissions().filter {
            ContextCompat.checkSelfPermission(this, it) != PackageManager.PERMISSION_GRANTED
        }
        if (missing.isNotEmpty()) {
            ActivityCompat.requestPermissions(this, missing.toTypedArray(), REQ_BLE)
        }
    }

    private fun runDiagnostics() {
        requestBlePermissionsIfNeeded()
        scanBox.removeAllViews()
        scanView.text = "Scanning for 12 seconds. Tap a device afterwards to find out what it is."
        diagnostics.start(
            onUpdate = { list -> showScanEntries(list) },
            onDone = { list ->
                showScanEntries(list)
                if (list.isEmpty()) {
                    scanView.text = "No Bluetooth devices found. Is the watch awake, and is " +
                        "Realme Fit disconnected from it?"
                }
            },
        )
    }

    private fun showScanEntries(entries: List<BleScanEntry>) {
        scanBox.removeAllViews()
        for (e in entries) {
            val label = buildString {
                append(e.name ?: "unnamed device")
                append("  ").append(e.address)
                append("  ").append(e.rssi).append(" dBm")
                if (e.advertisesHr) append("  <- HEART RATE")
            }
            scanBox.addView(Button(this).apply {
                text = label
                textSize = 11f
                setOnClickListener {
                    scanView.text = "Connecting to ${e.address}..."
                    diagnostics.inspect(e.address) { result -> scanView.text = result }
                }
            })
        }
    }

    private fun update() {
        val bpm = BpmBus.bpm
        bpmView.text = if (bpm > 0) "$bpm" else "--"
        bpmView.append(if (bpm > 0) " bpm" else "")
        sourceView.text = "source: ${BpmBus.sourceLabel}" +
            if (BpmBus.detail.isNotEmpty()) " - ${BpmBus.detail}" else ""

        manualBox.visibility =
            if (selectedSource == PulseBridgeService.SOURCE_MANUAL) View.VISIBLE else View.GONE

        highlight(bleButton, selectedSource == PulseBridgeService.SOURCE_BLE)
        highlight(hcButton, selectedSource == PulseBridgeService.SOURCE_HEALTH_CONNECT)
        highlight(manualButton, selectedSource == PulseBridgeService.SOURCE_MANUAL)

        val hcAvailable = HealthConnectSource.isAvailable(this)
        val hcGranted = hcAvailable && HealthConnectSource.hasPermission(this)
        val bleGranted = BleHrSource.hasPermissions(this)

        statusView.text = buildString {
            appendLine(if (bleGranted) "OK - bluetooth permission" else "MISSING - bluetooth permission")
            appendLine(if (hcAvailable) "OK - Health Connect installed" else "MISSING - Health Connect")
            appendLine(if (hcGranted) "OK - heart rate permission" else "MISSING - heart rate permission")
            appendLine(
                if (PulseBridgeService.isRunning) "OK - service on port 38217"
                else "STOPPED - service not running"
            )
            if (PulseBridgeService.isRunning) append("Clients: ${PulseBridgeService.clientCount}")
        }

        startButton.text =
            if (PulseBridgeService.isRunning) "Stop service" else "Start service"
    }

    private fun highlight(button: Button, active: Boolean) {
        button.alpha = if (active) 1f else 0.55f
        button.setTypeface(null, if (active) Typeface.BOLD else Typeface.NORMAL)
    }

    override fun onRequestPermissionsResult(
        requestCode: Int,
        permissions: Array<out String>,
        grantResults: IntArray,
    ) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        update()
    }

    companion object {
        private const val REQ_NOTIFICATIONS = 1002
        private const val REQ_BLE = 1003
    }
}
