package com.bachatas4.android.feature.settings

import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Button
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import com.bachatas4.android.designsystem.BachataPanel
import com.bachatas4.android.designsystem.theme.BachataPalette
import com.bachatas4.android.runtime.diagnostics.LabDiagnostics
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

@Composable
internal fun LabDiagnosticsPanel(gameActive: Boolean) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var busy by remember { mutableStateOf(false) }
    var report by remember { mutableStateOf<String?>(null) }
    var message by remember { mutableStateOf("") }
    var exportData by remember { mutableStateOf("") }
    LaunchedEffect(Unit) {
        report = withContext(Dispatchers.IO) { LabDiagnostics.lastQuickReport(context) }
    }
    val exporter = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("text/plain")) { uri ->
        if (uri != null) scope.launch {
            message = withContext(Dispatchers.IO) {
                runCatching {
                    val stream = requireNotNull(context.contentResolver.openOutputStream(uri, "w"))
                    stream.bufferedWriter().use { it.write(exportData) }
                    "Diagnostic report saved."
                }.getOrElse { "Export failed: " + it.javaClass.simpleName }
            }
        }
    }
    BachataPanel(modifier = Modifier.padding(horizontal = 16.dp).fillMaxWidth(), color = BachataPalette.RaisedSurface) {
        Column(Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Text("Lab diagnostics", color = BachataPalette.Primary)
            Text("CPU/JIT, memory, threading, and HLE checks. About 60 seconds maximum; no game needed.",
                color = BachataPalette.Secondary)
            Button(enabled = !gameActive && !busy && !LabDiagnostics.running, onClick = {
                busy = true
                message = "Running CPU diagnostics..."
                scope.launch {
                    try {
                        report = withContext(Dispatchers.IO) { LabDiagnostics.runQuick(context.applicationContext) }
                        message = "Diagnostic finished. Export the report for review."
                    } catch (error: kotlinx.coroutines.CancellationException) {
                        throw error
                    } catch (error: Exception) {
                        message = "Diagnostic unavailable: " + error.javaClass.simpleName
                    } finally { busy = false }
                }
            }) { Text(if (busy) "Running..." else "Run quick test") }
            report?.let { value ->
                Text(value.lineSequence().filter { it.contains(" PASS ") || it.contains(" FAIL ") ||
                    it.startsWith("BLOCKED:") }.take(3).joinToString("\n").ifBlank { "Saved diagnostic report available" })
                TextButton(enabled = !busy, onClick = {
                    exportData = value
                    exporter.launch("Bachata-quick-diagnostics.txt")
                }) { Text("Export quick test") }
            }
            TextButton(enabled = !busy, onClick = {
                scope.launch {
                    exportData = withContext(Dispatchers.IO) { LabDiagnostics.latestSessionReport(context) }
                    exporter.launch("Bachata-session-diagnostics.txt")
                }
            }) { Text("Export latest game diagnostics") }
            if (message.isNotBlank()) Text(message)
        }
    }
}
