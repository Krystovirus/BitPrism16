package com.bitprism16.ui.library

import android.content.res.AssetManager
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.IOException

/** Legal texts are part of the installed APK; no browser, network or file permission. */
@Composable
internal fun LicensesDialog(close: () -> Unit) {
    val assets = LocalContext.current.assets
    var file by rememberSaveable { mutableStateOf<String?>(null) }
    val path = file
    val entries by produceState<List<String>?>(null, path, assets) {
        value = null
        value = withContext(Dispatchers.IO) {
            try {
                if (path == null) {
                    fun walk(dir: String): List<String> = assets.list(dir).orEmpty().sorted().flatMap { item ->
                        val next = "$dir/$item"
                        if (assets.list(next).isNullOrEmpty()) listOf(next) else walk(next)
                    }
                    walk("licenses").map { it.removePrefix("licenses/") }
                } else {
                    assets.open("licenses/$path", AssetManager.ACCESS_STREAMING)
                        .bufferedReader(Charsets.UTF_8).use { reader ->
                            reader.lineSequence().flatMap { line ->
                                if (line.isEmpty()) sequenceOf(" ") else line.chunked(512).asSequence()
                            }.toList()
                        }
                }
            } catch (_: IOException) {
                if (path == null) emptyList() else listOf("Не удалось открыть документ / Cannot open this document.")
            }
        }
    }
    val back: () -> Unit = { if (file != null) file = null else close() }
    // Back from one file returns to the list; Back from the list returns to the library.
    BackHandler(enabled = true, onBack = back)
    AlertDialog(
        onDismissRequest = back,
        title = { Text(path?.substringAfterLast('/') ?: "Лицензии / Licenses") },
        text = {
            key(path) {
                LazyColumn(Modifier.fillMaxWidth().heightIn(max = 360.dp)) {
                    val all = entries
                    when {
                        all == null -> item { Text("Загрузка… / Loading…") }
                        all.isEmpty() -> item { Text("Нет доступных файлов / No files available.") }
                        path == null -> items(all, key = { it }) { name ->
                            Text(name, Modifier.fillMaxWidth().clickable { file = name }
                                .padding(vertical = 9.dp), style = MaterialTheme.typography.bodyMedium)
                        }
                        else -> items(all) { line -> Text(line, style = MaterialTheme.typography.bodySmall) }
                    }
                }
            }
        },
        confirmButton = { TextButton(onClick = back) { Text(if (path == null) "Закрыть / Close" else "Назад / Back") } }
    )
}
