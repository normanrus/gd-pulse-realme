package com.gdpulse.bridge

import android.content.Context
import androidx.health.connect.client.HealthConnectClient
import androidx.health.connect.client.permission.HealthPermission
import androidx.health.connect.client.records.HeartRateRecord
import androidx.health.connect.client.request.ReadRecordsRequest
import androidx.health.connect.client.time.TimeRangeFilter
import kotlinx.coroutines.runBlocking
import java.time.Instant

/**
 * Reads the newest heart-rate sample that some other app (Realme Fit and
 * friends) has written into Health Connect. Only useful if that app actually
 * syncs; the BLE source exists for the case where it does not.
 */
class HealthConnectSource(private val context: Context, private val pollMs: Long) : BpmSource {

    override val label = "Health Connect"

    @Volatile
    private var running = false

    private var thread: Thread? = null

    private val permission = HealthPermission.getReadPermission(HeartRateRecord::class)

    companion object {
        fun isAvailable(context: Context): Boolean =
            HealthConnectClient.getSdkStatus(context) == HealthConnectClient.SDK_AVAILABLE

        fun hasPermission(context: Context): Boolean = try {
            val client = HealthConnectClient.getOrCreate(context)
            runBlocking { client.permissionController.getGrantedPermissions().contains(
                HealthPermission.getReadPermission(HeartRateRecord::class)
            ) }
        } catch (_: Throwable) {
            false
        }
    }

    override fun start() {
        if (running) return
        running = true

        if (!isAvailable(context)) {
            BpmBus.reset(label, "Health Connect is not installed")
            return
        }
        if (!hasPermission(context)) {
            BpmBus.reset(label, "heart-rate permission not granted")
            return
        }

        BpmBus.reset(label, "reading from Health Connect")
        thread = Thread({
            val client = HealthConnectClient.getOrCreate(context)
            while (running) {
                try {
                    val resp = runBlocking {
                        client.readRecords(
                            ReadRecordsRequest(
                                recordType = HeartRateRecord::class,
                                timeRangeFilter = TimeRangeFilter.before(Instant.now()),
                                ascendingOrder = false,
                                pageSize = 5,
                            )
                        )
                    }
                    val rec = resp.records.firstOrNull()
                    val sample = rec?.samples?.maxByOrNull { it.time }
                    if (sample != null) {
                        val bpm = sample.beatsPerMinute.toInt()
                        val ageMs = System.currentTimeMillis() - sample.time.toEpochMilli()
                        if (bpm in 20..260) {
                            BpmBus.publish(bpm, label, "sample is ${ageMs / 1000}s old")
                        }
                    } else {
                        BpmBus.reset(label, "Health Connect has no heart-rate data")
                    }
                } catch (e: Throwable) {
                    BpmBus.reset(label, "read failed: ${e.message}")
                }
                try {
                    Thread.sleep(pollMs)
                } catch (_: InterruptedException) {
                    break
                }
            }
        }, "pulse-hc").apply { isDaemon = true; start() }
    }

    override fun stop() {
        running = false
        thread?.interrupt()
        thread = null
    }
}
