package com.bachatas4.android.runtime.session

import android.view.Surface
import com.bachatas4.android.model.RuntimeErrorCode
import com.bachatas4.android.runtime.diagnostics.DiagnosticReportContext
import com.bachatas4.android.runtime.diagnostics.ProcessTerminationInfo
import com.bachatas4.android.runtime.input.ControllerSnapshot
import java.util.concurrent.atomic.AtomicReference
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

data class RuntimeSurface(
    val surface: Surface,
    val width: Int,
    val height: Int,
)

data class FrameTelemetry(val fps: Float = 0f, val frameTimeMs: Float = 0f)

data class LabFrameSample(
    val presentedEvents: Long,
    val intervals: Int,
    val p95Ms: Double,
    val p99Ms: Double,
    val onePercentLowFps: Double,
    val gapsOver50Ms: Int,
)

sealed interface ManagedSessionState {
    data object Idle : ManagedSessionState
    data class Preparing(val stage: String) : ManagedSessionState
    data class Running(val gameId: String) : ManagedSessionState
    data class Failed(
        val code: RuntimeErrorCode,
        val detail: String,
        val reportContext: DiagnosticReportContext? = null,
    ) : ManagedSessionState
    data class Stopped(
        val exitCode: Int?,
        val termination: ProcessTerminationInfo? = null,
        val reportContext: DiagnosticReportContext? = null,
    ) : ManagedSessionState {
        val userRequestedStop: Boolean
            get() = termination?.userRequestedStop == true || reportContext?.userRequestedStop == true
        val isUnexpected: Boolean
            get() = !userRequestedStop && (
                (exitCode != null && exitCode != 0) ||
                    termination?.terminationKind?.let {
                        it != com.bachatas4.android.runtime.diagnostics.TerminationKind.EXITED &&
                            it != com.bachatas4.android.runtime.diagnostics.TerminationKind.CANCELLED_BY_USER
                    } == true
                )
    }
}

object ManagedSession {
    const val ACTION_START = "com.bachatas4.android.action.START_EMULATION"
    const val ACTION_STOP = "com.bachatas4.android.action.STOP_EMULATION"
    const val EXTRA_GAME_ID = "game_id"
    const val EXTRA_GAME_PATH = "game_path"
    const val EXTRA_VULKAN_DRIVER = "vulkan_driver"
    const val SERVICE_CLASS = "com.bachatas4.android.service.EmulationService"

    private val mutableSurface = MutableStateFlow<RuntimeSurface?>(null)
    private val mutableState = MutableStateFlow<ManagedSessionState>(ManagedSessionState.Idle)
    private val controllerSink = AtomicReference<((ControllerSnapshot) -> Unit)?>(null)
    private val controllerSlotSink = AtomicReference<((Int, ControllerSnapshot) -> Unit)?>(null)
    private val mutableFrameTelemetry = MutableStateFlow(FrameTelemetry())
    private val frameTimes = ArrayDeque<Long>()
    private var lastFrameNanos: Long? = null
    private var presentedEvents = 0L
    private var intervalWindow = ArrayDeque<Long>()

    @Synchronized
    fun resetFrameTelemetry() {
        frameTimes.clear()
        intervalWindow.clear()
        lastFrameNanos = null
        presentedEvents = 0L
        mutableFrameTelemetry.value = FrameTelemetry()
    }

    /** Samples are control-socket frame events, not GPU timestamp queries. */
    @Synchronized
    fun labFrameSample(): LabFrameSample {
        val sorted = intervalWindow.sorted()
        fun quantile(q: Double): Double {
            if (sorted.isEmpty()) return 0.0
            return sorted[(kotlin.math.ceil(sorted.size * q).toInt() - 1).coerceIn(0, sorted.lastIndex)] / 1e6
        }
        val slowCount = kotlin.math.ceil(sorted.size * 0.01).toInt()
        val slowMean = if (slowCount == 0) 0.0 else sorted.takeLast(slowCount).average()
        return LabFrameSample(presentedEvents, sorted.size, quantile(0.95), quantile(0.99),
            if (slowMean > 0) 1e9 / slowMean else 0.0,
            sorted.count { it > 50_000_000L })
    }
    val surface: StateFlow<RuntimeSurface?> = mutableSurface
    val state: StateFlow<ManagedSessionState> = mutableState
    val frameTelemetry: StateFlow<FrameTelemetry> = mutableFrameTelemetry

    fun attachSurface(value: RuntimeSurface) { mutableSurface.value = value }
    fun detachSurface(surface: Surface) {
        if (mutableSurface.value?.surface === surface) mutableSurface.value = null
    }
    fun update(value: ManagedSessionState) { mutableState.value = value }
    fun attachControllerSink(sink: (ControllerSnapshot) -> Unit) { controllerSink.set(sink) }
    fun detachControllerSink(sink: (ControllerSnapshot) -> Unit) { controllerSink.compareAndSet(sink, null) }
    fun submitController(snapshot: ControllerSnapshot) { submitController(0, snapshot) }
    fun attachControllerSlotSink(sink: (Int, ControllerSnapshot) -> Unit) { controllerSlotSink.set(sink) }
    fun detachControllerSlotSink(sink: (Int, ControllerSnapshot) -> Unit) { controllerSlotSink.compareAndSet(sink, null) }
    fun submitController(slot: Int, snapshot: ControllerSnapshot) {
        require(slot in 0..3) { "Controller slot must be 0..3" }
        controllerSlotSink.get()?.invoke(slot, snapshot)
        if (slot == 0) controllerSink.get()?.invoke(snapshot)
    }
    @Synchronized
    fun recordPresentedFrame(nowNanos: Long = System.nanoTime()) {
        val last = lastFrameNanos
        if (last != null && nowNanos <= last) {
            resetFrameTelemetry()
        } else if (last != null) {
            intervalWindow.addLast(nowNanos - last)
            if (intervalWindow.size > 300) intervalWindow.removeFirst()
        }
        presentedEvents++
        lastFrameNanos = nowNanos
        frameTimes.addLast(nowNanos)
        if (frameTimes.size > 1024) frameTimes.removeFirst()
        val cutoff = nowNanos - 1_000_000_000L
        while (frameTimes.firstOrNull()?.let { it < cutoff } == true) frameTimes.removeFirst()
        val intervals = frameTimes.size - 1
        if (intervals > 0) {
            val duration = nowNanos - frameTimes.first()
            val fps = intervals * 1_000_000_000f / duration.coerceAtLeast(1L)
            mutableFrameTelemetry.value = FrameTelemetry(fps, 1000f / fps.coerceAtLeast(0.01f))
        }
    }
    @Synchronized
    fun refreshFrameTelemetry(nowNanos: Long = System.nanoTime()) {
        val last = lastFrameNanos ?: return
        val idleNanos = nowNanos - last
        if (idleNanos >= 1_000_000_000L) {
            mutableFrameTelemetry.value = FrameTelemetry(0f, idleNanos / 1_000_000f)
        }
    }
}
