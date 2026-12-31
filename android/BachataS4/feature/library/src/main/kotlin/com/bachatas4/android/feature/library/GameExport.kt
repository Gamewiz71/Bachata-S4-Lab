package com.bachatas4.android.feature.library

import android.content.Context
import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts.CreateDocument
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.platform.LocalContext
import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import androidx.lifecycle.viewmodel.compose.viewModel
import com.bachatas4.android.data.ImportManager
import com.bachatas4.android.model.Game
import java.io.IOException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.launch

internal class GameExportModel : ViewModel() {
    data class Status(val message: String, val busy: Boolean = false, val failed: Boolean = false)
    val status = MutableStateFlow<Status?>(null)

    fun save(app: Context, path: String, uri: Uri) {
        if (!status.compareAndSet(null, Status("Finding game files…", busy = true))) return
        viewModelScope.launch(Dispatchers.IO) {
            try {
                check(!ImportManager.isBusy()) { "Wait for the import to finish and try again." }
                val stream = app.contentResolver.openOutputStream(uri, "w")
                    ?: throw IOException("Cannot open the destination.")
                val count = stream.use { output ->
                    GameFileArchive.write(app.filesDir, path, output) { done, total ->
                        ensureActive()
                        status.value = Status("Writing file ${done + 1} of $total…", busy = true)
                    }
                }
                status.value = Status("Saved $count files in the ZIP. The installed game is unchanged.")
            } catch (e: Exception) {
                val removed = runCatching { app.contentResolver.delete(uri, null, null) > 0 }.getOrDefault(false)
                val detail = when (e) {
                    is SecurityException -> "Choose a writable folder."
                    is IOException -> "Check the installed files and free space, then try again."
                    else -> "Check that the game is installed and no import is running."
                }
                status.value = Status(detail + if (removed) "" else " Discard any incomplete ZIP.", failed = true)
            }
        }
    }
}

@Composable
internal fun rememberGameExport(): (Game) -> Unit {
    val model: GameExportModel = viewModel()
    val app = LocalContext.current.applicationContext
    val status by model.status.collectAsState()
    var path by rememberSaveable { mutableStateOf<String?>(null) }
    var name by rememberSaveable { mutableStateOf<String?>(null) }
    val picker = rememberLauncherForActivityResult(CreateDocument("application/zip")) { uri ->
        val source = path
        path = null
        if (uri != null && source != null) model.save(app, source, uri)
    }
    name?.let { filename ->
        AlertDialog(
            onDismissRequest = { name = null; path = null },
            title = { Text("Export Game Files") },
            text = { Text("Save eboot.bin, game modules and param.sfo together in $filename. Saves and bulk game data stay on this device.") },
            confirmButton = {
                TextButton(onClick = {
                    name = null
                    try {
                        picker.launch(filename)
                    } catch (_: android.content.ActivityNotFoundException) {
                        path = null
                        model.status.value = GameExportModel.Status("No document picker is available.", failed = true)
                    }
                }) { Text("Choose location") }
            },
            dismissButton = { TextButton(onClick = { name = null; path = null }) { Text("Cancel") } },
        )
    }
    status?.let { result ->
        val close = { if (!result.busy) model.status.value = null }
        AlertDialog(
            onDismissRequest = close,
            title = { Text(when {
                result.busy -> "Exporting game files"
                result.failed -> "Export failed"
                else -> "Export complete"
            }) },
            text = { Text(result.message) },
            confirmButton = {
                if (result.busy) LinearProgressIndicator()
                else TextButton(onClick = close) { Text("Done") }
            },
        )
    }
    return { game ->
        if (path == null && status == null) {
            path = game.relativePath
            name = game.id.replace(Regex("[^A-Za-z0-9_-]"), "_") + "-game-files.zip"
        }
    }
}
