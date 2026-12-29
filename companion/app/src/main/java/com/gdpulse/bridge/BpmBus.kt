package com.gdpulse.bridge

/**
 * Single place where the active heart-rate source publishes the current value.
 * The TCP service reads it; the UI reads it. Keeps the transport independent of
 * whichever source happens to be available on this phone.
 */
object BpmBus {
    @Volatile var bpm: Int = -1
        private set
    @Volatile var sourceLabel: String = "none"
        private set
    @Volatile var detail: String = ""
        private set
    @Volatile var updatedAt: Long = 0L
        private set

    fun publish(value: Int, source: String, detail: String = "") {
        bpm = value
        sourceLabel = source
        this.detail = detail
        updatedAt = System.currentTimeMillis()
    }

    fun reset(source: String, detail: String = "") {
        bpm = -1
        sourceLabel = source
        this.detail = detail
        updatedAt = System.currentTimeMillis()
    }
}

interface BpmSource {
    val label: String
    fun start()
    fun stop()
}

/** Slider-driven value: lets the whole pipeline be verified without a watch. */
class ManualSource : BpmSource {
    override val label = "Manual"

    override fun start() = BpmBus.reset(label, "drag the slider to set a value")

    override fun stop() = Unit

    fun set(value: Int) = BpmBus.publish(value, label, "manual")
}
