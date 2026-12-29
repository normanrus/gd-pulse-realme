package com.gdpulse.bridge

import android.annotation.SuppressLint
import android.bluetooth.BluetoothManager
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.os.Handler
import android.os.Looper

/**
 * Ten-second scan of every nearby BLE device, recording whether each one
 * advertises the standard heart-rate service. This is the quickest way to find
 * out whether a given watch can be read directly, since a vendor app syncing to
 * Health Connect is a separate (and often missing) feature.
 */
@SuppressLint("MissingPermission")
class BleDiagnostics(private val context: Context) {

    private val handler = Handler(Looper.getMainLooper())
    private val found = LinkedHashMap<String, String>()
    private var scanning = false

    private val adapter get() =
        (context.getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager)?.adapter

    fun start(onUpdate: (List<String>) -> Unit, onDone: (List<String>) -> Unit) {
        if (scanning) return
        scanning = true
        found.clear()
        onUpdate(emptyList())

        val scanner = adapter?.bluetoothLeScanner
        if (scanner == null) {
            scanning = false
            onDone(listOf("Bluetooth is unavailable or switched off"))
            return
        }

        val callback = object : ScanCallback() {
            override fun onScanResult(callbackType: Int, result: ScanResult) {
                val uuids = result.scanRecord?.serviceUuids?.map { it.uuid.toString() } ?: emptyList()
                val hasHr = uuids.contains(BleHrSource.HR_SERVICE.toString())
                val name = result.scanRecord?.deviceName ?: result.device.name ?: "(no name)"
                found[result.device.address] =
                    "$name  ${result.device.address}" + if (hasHr) "   <- HEART RATE" else ""
                onUpdate(found.values.toList())
            }

            override fun onScanFailed(errorCode: Int) {
                scanning = false
                onDone(listOf("Scan failed, code $errorCode"))
            }
        }

        val settings = ScanSettings.Builder()
            .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY)
            .build()

        try {
            scanner.startScan(null, settings, callback)
        } catch (e: Throwable) {
            scanning = false
            onDone(listOf("Scan failed: ${e.message}"))
            return
        }

        handler.postDelayed({
            try {
                scanner.stopScan(callback)
            } catch (_: Throwable) {
            }
            scanning = false
            val result = if (found.isEmpty()) {
                listOf("No BLE devices found. Is the watch awake and paired?")
            } else {
                found.values.toList()
            }
            onDone(result)
        }, 10000)
    }
}
