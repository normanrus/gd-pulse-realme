package com.gdpulse.bridge

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.os.Build
import android.os.Handler
import android.os.Looper
import java.util.UUID

data class BleScanEntry(
    val address: String,
    val name: String?,
    val rssi: Int,
    val advertisesHr: Boolean,
)

/**
 * Scan and inspect helper. Names are frequently absent from BLE advertisements,
 * so a list of bare MAC addresses is normal; the only way to learn what a device
 * is, and whether it exposes a heart-rate service, is to connect to it. That is
 * what [inspect] does.
 */
@SuppressLint("MissingPermission")
class BleDiagnostics(private val context: Context) {

    private val handler = Handler(Looper.getMainLooper())
    private val found = LinkedHashMap<String, BleScanEntry>()
    private val devices = HashMap<String, BluetoothDevice>()
    private var scanning = false
    private var gatt: BluetoothGatt? = null

    private val adapter get() =
        (context.getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager)?.adapter

    fun start(onUpdate: (List<BleScanEntry>) -> Unit, onDone: (List<BleScanEntry>) -> Unit) {
        if (scanning) return
        scanning = true
        found.clear()
        devices.clear()
        onUpdate(emptyList())

        val scanner = adapter?.bluetoothLeScanner
        if (scanner == null) {
            scanning = false
            onDone(emptyList())
            return
        }

        val callback = object : ScanCallback() {
            override fun onScanResult(callbackType: Int, result: ScanResult) {
                val uuids = result.scanRecord?.serviceUuids?.map { it.uuid.toString() } ?: emptyList()
                val entry = BleScanEntry(
                    address = result.device.address,
                    name = result.scanRecord?.deviceName ?: runCatching { result.device.name }.getOrNull(),
                    rssi = result.rssi,
                    advertisesHr = uuids.contains(BleHrSource.HR_SERVICE.toString()),
                )
                found[entry.address] = entry
                devices[entry.address] = result.device
                onUpdate(found.values.sortedByDescending { it.rssi })
            }

            override fun onScanFailed(errorCode: Int) {
                scanning = false
                onDone(emptyList())
            }
        }

        val settings = ScanSettings.Builder()
            .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY)
            .build()

        try {
            scanner.startScan(null, settings, callback)
        } catch (e: Throwable) {
            scanning = false
            onDone(emptyList())
            return
        }

        handler.postDelayed({
            runCatching { scanner.stopScan(callback) }
            scanning = false
            onDone(found.values.sortedByDescending { it.rssi })
        }, 12000)
    }

    /**
     * Connects to one device, reads its GAP name and enumerates services, then
     * disconnects. Reports whether the standard heart-rate service is present.
     */
    fun inspect(address: String, onResult: (String) -> Unit) {
        val device = devices[address]
        if (device == null) {
            onResult("Scan again, the device is no longer known")
            return
        }
        closeGatt()

        var reported = false
        var services: List<String> = emptyList()
        var hasHr = false

        fun finish(message: String) {
            if (reported) return
            reported = true
            handler.removeCallbacksAndMessages(null)
            closeGatt()
            onResult(message)
        }

        fun describe(name: String?): String {
            val label = name ?: "unnamed device"
            return buildString {
                appendLine(label)
                appendLine(address)
                appendLine(if (hasHr) "Heart-rate service: YES" else "Heart-rate service: no")
                append("Services (${services.size}): ")
                append(services.take(4).joinToString(", ") { it.substring(4, 8) })
            }
        }

        val cb = object : BluetoothGattCallback() {
            override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
                if (newState == BluetoothProfile.STATE_CONNECTED) {
                    runCatching { g.discoverServices() }
                } else if (newState == BluetoothProfile.STATE_DISCONNECTED && !reported) {
                    finish("Could not connect to $address. It may be paired with another app.")
                }
            }

            override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
                services = g.services.map { it.uuid.toString() }
                hasHr = services.any { it.equals(BleHrSource.HR_SERVICE.toString(), ignoreCase = true) }

                val nameChar = g.getService(GAP_SERVICE)?.getCharacteristic(GAP_NAME)
                if (nameChar != null) {
                    val ok = runCatching {
                        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                            g.readCharacteristic(nameChar) == BluetoothGatt.GATT_SUCCESS
                        } else {
                            g.readCharacteristic(nameChar)
                        }
                    }.getOrDefault(false)
                    if (ok) return
                }
                finish(describe(null))
            }

            override fun onCharacteristicRead(
                g: BluetoothGatt,
                ch: BluetoothGattCharacteristic,
                value: ByteArray,
                status: Int,
            ) {
                finish(describe(String(value, Charsets.UTF_8).trim().ifEmpty { null }))
            }

            @Deprecated("Used on Android 12 and below")
            override fun onCharacteristicRead(
                g: BluetoothGatt,
                ch: BluetoothGattCharacteristic,
                status: Int,
            ) {
                val value = ch.value ?: ByteArray(0)
                finish(describe(String(value, Charsets.UTF_8).trim().ifEmpty { null }))
            }
        }

        gatt = runCatching {
            device.connectGatt(context, false, cb, BluetoothDevice.TRANSPORT_LE)
        }.getOrNull()

        if (gatt == null) {
            finish("Could not start a connection to $address")
            return
        }
        handler.postDelayed({ finish("No response from $address (timed out)") }, 10000)
    }

    private fun closeGatt() {
        runCatching { gatt?.close() }
        gatt = null
    }

    companion object {
        val GAP_SERVICE: UUID = UUID.fromString("00001800-0000-1000-8000-00805f9b34fb")
        val GAP_NAME: UUID = UUID.fromString("00002a00-0000-1000-8000-00805f9b34fb")
    }
}
