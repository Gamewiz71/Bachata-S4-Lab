package com.bachatas4.android.runtime.diagnostics

import android.app.ActivityManager
import android.content.Context
import android.os.Build
import android.os.PowerManager
import android.os.Process
import android.os.SystemClock
import com.bachatas4.android.runtime.install.RuntimeManifest
import com.bachatas4.android.runtime.process.RuntimeProbeExecutionMode
import com.bachatas4.android.runtime.process.RuntimeProbeLauncher
import com.bachatas4.android.runtime.process.RuntimeProbeRequest
import com.bachatas4.android.runtime.session.ManagedSession
import java.io.File
import java.io.RandomAccessFile
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.StandardCopyOption
import java.util.Locale
import java.util.concurrent.atomic.AtomicBoolean
import kotlinx.coroutines.delay
import kotlinx.serialization.json.Json

/** Independent LSX4-style local lab capture, using Bachata's actual backend and logs. */
object LabDiagnostics {
    private val inProgress = AtomicBoolean(false)
    val running: Boolean get() = inProgress.get()
    private const val MAX_TAIL_BYTES = 128 * 1024
    private const val CAPTURE_SECONDS = 60

    fun deviceLine(context: Context): String {
        val mem = ActivityManager.MemoryInfo()
        context.getSystemService(ActivityManager::class.java)?.getMemoryInfo(mem)
        val thermal = context.getSystemService(PowerManager::class.java)?.currentThermalStatus ?: -1
        val soc = Build.SOC_MODEL.orEmpty()
        val family = if (soc.contains("SM8550", ignoreCase = true)) "Snapdragon 8 Gen 2 family" else "generic"
        return "model=" + Build.MODEL + " sdk=" + Build.VERSION.SDK_INT + " soc=" + soc +
            " family=" + family + " abis=" + Build.SUPPORTED_ABIS.joinToString(",") +
            " logicalCpu=" + Runtime.getRuntime().availableProcessors() +
            " ramTotalBytes=" + mem.totalMem + " ramAvailableBytes=" + mem.availMem +
            " thermalStatus=" + thermal
    }

    /** Sample even if the guest hangs before sending its first frame. */
    suspend fun capture(context: Context, session: Path, checkpoint: () -> String?) {
        val origin = SystemClock.elapsedRealtime()
        val output = session.resolve("lab-samples.csv").toFile()
        output.writeText("elapsedMs,checkpoint,availableRamBytes,thermalStatus,appCpuTimeMs,frameEvents,fps,meanFrameMs,p95Ms,p99Ms,onePercentLowFps,gapsOver50ms\n")
        repeat(CAPTURE_SECONDS) {
            ManagedSession.refreshFrameTelemetry()
            val timing = ManagedSession.labFrameSample()
            val avg = ManagedSession.frameTelemetry.value
            val mem = ActivityManager.MemoryInfo()
            context.getSystemService(ActivityManager::class.java)?.getMemoryInfo(mem)
            val thermal = context.getSystemService(PowerManager::class.java)?.currentThermalStatus ?: -1
            output.appendText(String.format(Locale.ROOT, "%d,%s,%d,%d,%d,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%d\n",
                SystemClock.elapsedRealtime() - origin, checkpoint() ?: "none", mem.availMem, thermal,
                Process.getElapsedCpuTime(), timing.presentedEvents, avg.fps, avg.frameTimeMs,
                timing.p95Ms, timing.p99Ms, timing.onePercentLowFps, timing.gapsOver50Ms))
            delay(1_000)
        }
    }

    private fun tail(file: File): String {
        if (!file.isFile) return "[not available]"
        return runCatching {
            RandomAccessFile(file, "r").use {
                val length = minOf(it.length(), MAX_TAIL_BYTES.toLong()).toInt()
                it.seek(it.length() - length)
                val bytes = ByteArray(length)
                it.readFully(bytes)
                bytes.toString(Charsets.UTF_8)
            }
        }.getOrElse { "[unreadable]" }
    }

    internal fun compatibilitySummary(logs: List<String>): String {
        val markers = listOf("Linker: Stub resolved ", "Not Resolved ", "FEX: unresolved HLE ",
            "FEX HLE call ", "Device lost", "Skipping frame!", "compile failed:")
        val counts = sortedMapOf<String, Int>()
        logs.forEach { log ->
            log.lineSequence().forEach { line ->
                val marker = markers.firstOrNull { line.contains(it, ignoreCase = true) }
                if (marker != null) {
                    val key = if (marker.startsWith("Linker") || marker == "Not Resolved " ||
                        marker.startsWith("FEX:")) line.substringAfter(marker).take(180).let { marker + it }
                    else marker
                    if (counts.size < 200 || key in counts) counts[key] = (counts[key] ?: 0) + 1
                }
            }
        }
        return buildString {
            appendLine("Compatibility indicators (bounded log tails; counts are log occurrences, not guest invocations)")
            if (counts.isEmpty()) appendLine("No matching indicators in sampled logs; this does not establish compatibility.")
            counts.forEach { (key, count) -> appendLine("$count $key") }
        }
    }

    private fun latestSession(context: Context): File? =
        File(context.filesDir, "logs").listFiles()?.filter { it.isDirectory && File(it, "session.json").isFile }
            ?.maxByOrNull { it.name }

    fun latestSessionReport(context: Context): String {
        val session = latestSession(context) ?: return "No recorded game session yet."
        val app = tail(File(session, "application.log"))
        val guest = tail(File(session, "shadps4.log"))
        val internal = tail(File(session, "shadps4-internal.log"))
        val text = buildString {
            appendLine("Bachata Lab local session diagnostics")
            appendLine(deviceLine(context))
            appendLine("Frame metrics are host control-socket events; GPU wall timings are not hardware timestamps.")
            appendLine(tail(File(session, "session.json")))
            appendLine(tail(File(session, "lab-samples.csv")))
            appendLine(compatibilitySummary(listOf(guest, internal)))
            appendLine("--- app log ---")
            appendLine(app)
            appendLine("--- guest backend log ---")
            appendLine(guest)
            appendLine("--- internal log ---")
            appendLine(internal)
        }
        return DiagnosticRedactor(appRoot = context.filesDir.parent, packageName = context.packageName).redactText(text)
    }

    private fun installedRuntime(context: Context): File? {
        val root = File(context.filesDir, "runtime").canonicalFile
        val manifest = runCatching {
            context.assets.open("runtime/manifest.json").bufferedReader().use {
                Json { ignoreUnknownKeys = true }.decodeFromString<RuntimeManifest>(it.readText())
            }
        }.getOrNull()
        fun valid(dir: File) = dir.isDirectory && dir.canonicalFile.parentFile == root &&
            File(dir, "host/fexcore-smoke").isFile && File(dir, "host/fexcore-guest-harness").isFile
        if (manifest != null) return File(root, manifest.runtimeVersion).takeIf(::valid)
        // Do not guess between different downloaded revisions.
        return root.listFiles()?.filter(::valid)?.singleOrNull()
    }

    private fun reportFile(context: Context) = File(context.filesDir, "lab/last-quick-test.txt")
    fun lastQuickReport(context: Context): String? = reportFile(context).takeIf(File::isFile)?.let(::tail)

    /** Two real ARM64 FEX tests; no commercial game or firmware needed.
     * Each process gets 25 seconds plus bounded shutdown time. */
    fun runQuick(context: Context): String {
        check(inProgress.compareAndSet(false, true)) { "Diagnostic already running" }
        try {
            val runtime = installedRuntime(context)
            val start = SystemClock.elapsedRealtime()
            val text = buildString {
                appendLine("Bachata Lab quick CPU diagnostic")
                appendLine(deviceLine(context))
                if (runtime == null) {
                    appendLine("BLOCKED: installed runtime is absent, ambiguous, or missing the FEX probes. Complete runtime setup.")
                } else {
                    appendLine("Runtime revision: " + runtime.name)
                    val tests = listOf(
                        "fexcore-smoke" to listOf("FEXCORE_SMOKE_OK"),
                        "fexcore-guest-harness" to listOf("FEXCORE_GUEST_ENGINE_OK", "FEXCORE_GUEST_CPU_OK", "HLE_VENEER_OK"),
                    )
                    for ((name, markers) in tests) {
                        val before = SystemClock.elapsedRealtime()
                        val result = runCatching {
                            RuntimeProbeLauncher().run(RuntimeProbeRequest(
                                nativeLibraryDir = File(context.applicationInfo.nativeLibraryDir).toPath(),
                                runtimeRoot = runtime.toPath(),
                                executable = File(runtime, "host/$name").toPath(),
                                environment = mapOf("GLIBC_TUNABLES" to "glibc.pthread.rseq=0"),
                                executionMode = RuntimeProbeExecutionMode.HOST_GLIBC_NATIVE,
                            ), timeoutSeconds = 25)
                        }
                        val elapsed = SystemClock.elapsedRealtime() - before
                        result.onSuccess { value ->
                            val lines = value.output.lineSequence().toList()
                            val pass = value.exitCode == 0 && markers.all { marker ->
                                lines.any { it == marker || it.startsWith("$marker ") }
                            }
                            appendLine("$name " + (if (pass) "PASS" else "FAIL") + " exit=" + value.exitCode + " elapsedMs=$elapsed")
                            appendLine(value.output)
                        }.onFailure {
                            appendLine("$name FAIL elapsedMs=$elapsed " + (it.message ?: it.javaClass.simpleName))
                        }
                    }
                }
                appendLine("Elapsed ms: " + (SystemClock.elapsedRealtime() - start))
                appendLine("These are CPU/JIT, threading, TLS, mapping and HLE harness checks; they do not test game rendering, audio, or PS5.")
            }
            val sanitized = DiagnosticRedactor(appRoot = context.filesDir.parent, packageName = context.packageName).redactText(text)
            val file = reportFile(context)
            file.parentFile?.mkdirs()
            val tmp = File(file.parentFile, file.name + ".tmp")
            tmp.writeText(sanitized)
            try {
                Files.move(tmp.toPath(), file.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE)
            } finally { tmp.delete() }
            return sanitized
        } finally { inProgress.set(false) }
    }
}
