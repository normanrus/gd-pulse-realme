package com.gdpulse.bridge

import android.Manifest
import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.ParcelUuid
import android.util.Log
import androidx.core.content.ContextCompat
import java.util.UUID

/**
 * Reads heart rate straight from any device that exposes the standard BLE
 * Heart Rate Service (0x180D). No vendor protocol, so it works with chest
 * straps and with any watch that advertises the standard profile.
 */
@SuppressLint("MissingPermission")
class BleHrSource(private val context: Context) : BpmSource {

    override val label = "BLE watch"

    private val handler = Handler(Looper.getMainLooper())
    private var gatt: BluetoothGatt? = null
    private var running = false
    private var deviceName: String = ""
    private var timeout: Runnable? = null

    private val adapter: BluetoothAdapter?
        get() = (context.getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager)?.adapter

    companion object {
        private const val TAG = "pulse-bridge"
        val HR_SERVICE: UUID = UUID.fromString("0000180d-0000-1000-8000-00805f9b34fb")
        val HR_MEASUREMENT: UUID = UUID.fromString("00002a37-0000-1000-8000-00805f9b34fb")
        val CCCD: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

        /** Permissions this class needs, which differ before and after Android 12. */
        fun requiredPermissions(): List<String> =
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                listOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
            } else {
                listOf(Manifest.permission.ACCESS_FINE_LOCATION)
            }

        fun hasPermissions(context: Context): Boolean = requiredPermissions().all {
            ContextCompat.checkSelfPermission(context, it) == PackageManager.PERMISSION_GRANTED
        }
    }

    override fun start() {
        if (running) return
        running = true

        if (!hasPermissions(context)) {
            BpmBus.reset(label, "bluetooth permission not granted")
            return
        }
        val ad = adapter
        if (ad == null) {
            BpmBus.reset(label, "this phone has no bluetooth")
            return
        }
        if (!ad.isEnabled) {
            BpmBus.reset(label, "bluetooth is switched off")
            return
        }
        beginScan()
    }

    override fun stop() {
        running = false
        timeout?.let { handler.removeCallbacks(it) }
        timeout = null
        try {
            adapter?.bluetoothLeScanner?.stopScan(scanCallback)
        } catch (_: Throwable) {
        }
        closeGatt()
    }

    private fun beginScan() {
        if (!running) return
        val scanner = adapter?.bluetoothLeScanner
        if (scanner == null) {
            BpmBus.reset(label, "bluetooth scanner unavailable")
            return
        }

        BpmBus.reset(label, "scanning for a heart-rate device...")
        val filter = ScanFilter.Builder().setServiceUuid(ParcelUuid(HR_SERVICE)).build()
        val settings = ScanSettings.Builder()
            .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY)
            .build()
        try {
            scanner.startScan(listOf(filter), settings, scanCallback)
        } catch (e: Throwable) {
            BpmBus.reset(label, "scan failed: ${e.message}")
            return
        }

        timeout = Runnable {
            if (gatt == null) {
                try {
                    adapter?.bluetoothLeScanner?.stopScan(scanCallback)
                } catch (_: Throwable) {
                }
                scheduleRetry("no heart-rate device found nearby")
            }
        }
        handler.postDelayed(timeout!!, 15000)
    }

    private fun scheduleRetry(reason: String) {
        if (!running) return
        BpmBus.reset(label, reason)
        handler.postDelayed({ if (running && gatt == null) beginScan() }, 5000)
    }

    private val scanCallback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            if (!running || gatt != null) return
            timeout?.let { handler.removeCallbacks(it) }
            try {
                adapter?.bluetoothLeScanner?.stopScan(this)
            } catch (_: Throwable) {
            }
            deviceName = result.scanRecord?.deviceName ?: result.device.name ?: "unknown"
            connect(result.device)
        }

        override fun onScanFailed(errorCode: Int) {
            scheduleRetry("scan failed (code $errorCode)")
        }
    }

    private fun connect(device: BluetoothDevice) {
        BpmBus.reset(label, "connecting to $deviceName")
        try {
            gatt = device.connectGatt(context, false, gattCallback, BluetoothDevice.TRANSPORT_LE)
        } catch (e: Throwable) {
            scheduleRetry("connect failed: ${e.message}")
        }
    }

    private fun closeGatt() {
        try {
            gatt?.close()
        } catch (_: Throwable) {
        }
        gatt = null
    }

    private val gattCallback = object : android.bluetooth.BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            if (newState == android.bluetooth.BluetoothProfile.STATE_CONNECTED) {
                BpmBus.reset(label, "connected to $deviceName, reading")
                try {
                    g.discoverServices()
                } catch (_: Throwable) {
                }
            } else if (newState == android.bluetooth.BluetoothProfile.STATE_DISCONNECTED) {
                closeGatt()
                scheduleRetry("disconnected from $deviceName")
            }
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            val service = g.getService(HR_SERVICE)
            val ch = service?.getCharacteristic(HR_MEASUREMENT)
            if (ch == null) {
                closeGatt()
                scheduleRetry("$deviceName has no heart-rate service")
                return
            }
            try {
                g.setCharacteristicNotification(ch, true)
                val desc: BluetoothGattDescriptor? = ch.getDescriptor(CCCD)
                if (desc == null) {
                    BpmBus.reset(label, "$deviceName did not expose a notify descriptor")
                    return
                }
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                    g.writeDescriptor(desc, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE)
                } else {
                    desc.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
                    g.writeDescriptor(desc)
                }
            } catch (e: Throwable) {
                BpmBus.reset(label, "could not subscribe: ${e.message}")
            }
        }

        override fun onDescriptorWrite(g: BluetoothGatt, d: BluetoothGattDescriptor, status: Int) {
            if (status == BluetoothGatt.GATT_SUCCESS) {
                BpmBus.reset(label, "waiting for $deviceName to send a reading")
            }
        }

        // Android 13+ delivers the payload here; older versions fill in ch.value.
        override fun onCharacteristicChanged(
            g: BluetoothGatt,
            ch: BluetoothGattCharacteristic,
            value: ByteArray,
        ) {
            parse(value)
        }

        @Deprecated("Used on Android 12 and below")
        override fun onCharacteristicChanged(g: BluetoothGatt, ch: BluetoothGattCharacteristic) {
            val value = ch.value ?: return
            parse(value)
        }
    }

    private fun parse(data: ByteArray) {
        if (data.size < 2) return
        val flags = data[0].toInt() and 0xFF
        val bpm = if (flags and 0x01 != 0) {
            if (data.size < 3) return
            (data[1].toInt() and 0xFF) or ((data[2].toInt() and 0xFF) shl 8)
        } else {
            data[1].toInt() and 0xFF
        }
        if (bpm in 20..260) BpmBus.publish(bpm, label, deviceName)
        else Log.w(TAG, "ignoring implausible bpm $bpm")
    }
}
