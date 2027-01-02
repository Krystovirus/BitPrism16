package com.bitprism16.ui.library

import android.provider.OpenableColumns
import android.widget.Toast
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bitprism16.firmware.FirmwareStore
import com.bitprism16.ui.theme.PrismCyan
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** Explicit slot + SAF file selector; no downloads, broad storage permission or raw path input. */
@Composable
fun FirmwareImportButton(requestedSlot: String? = null, onRequestHandled: () -> Unit = {}) {
    val context = LocalContext.current.applicationContext
    val scope = rememberCoroutineScope()
    var show by rememberSaveable { mutableStateOf(false) }
    var pending by rememberSaveable { mutableStateOf<String?>(null) }
    var busy by remember { mutableStateOf(false) }
    var revision by remember { mutableIntStateOf(0) }
    val slots = FirmwareStore.Slot.values()
    var preferred by rememberSaveable { mutableStateOf<String?>(null) }
    LaunchedEffect(requestedSlot) {
        if (requestedSlot != null && slots.any { it.name == requestedSlot }) {
            preferred = requestedSlot
            show = true
            onRequestHandled()
        }
    }
    val installed = remember(revision, show) { slots.associateWith { FirmwareStore.isInstalled(context.filesDir, it) } }
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        val slot = slots.firstOrNull { it.name == pending }
        pending = null
        if (uri != null && slot != null) {
            busy = true
            scope.launch {
                try {
                    withContext(Dispatchers.IO) {
                        val resolver = context.contentResolver
                        val name = resolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
                            if (c.moveToFirst()) c.getString(0) else null
                        }
                        resolver.openInputStream(uri)?.use { input ->
                            FirmwareStore.install(context.filesDir, slot, name, input)
                        } ?: error("Не удалось открыть выбранный файл")
                    }
                    revision++
                    Toast.makeText(context, "Импортирован: ${slot.fileName}", Toast.LENGTH_SHORT).show()
                } catch (e: CancellationException) {
                    throw e
                } catch (e: Exception) {
                    Toast.makeText(context, "Firmware не импортирован: ${e.message}", Toast.LENGTH_LONG).show()
                } finally {
                    busy = false
                }
            }
        }
    }
    Text(
        text = "Firmware",
        color = PrismCyan,
        fontSize = 11.sp,
        fontWeight = FontWeight.Bold,
        modifier = Modifier
            .clip(RoundedCornerShape(999.dp))
            .background(Color(0xFF111827))
            .border(1.dp, PrismCyan, RoundedCornerShape(999.dp))
            .clickable { preferred = null; show = true }
            .padding(horizontal = 12.dp, vertical = 5.dp)
    )
    if (show) {
        AlertDialog(
            onDismissRequest = { if (!busy && pending == null) show = false },
            title = { Text("Локальные firmware") },
            text = {
                Column(Modifier.fillMaxWidth().heightIn(max = 440.dp).verticalScroll(rememberScrollState())) {
                    Text("Необязательно для обычных игр. Выбирай только собственные легально полученные файлы. Проверяются имя и размер, не подлинность содержимого.")
                    Spacer(Modifier.height(8.dp))
                    for (slot in slots.sortedBy { it.name != preferred }) {
                        Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                            Column(Modifier.weight(1f)) {
                                Text(if (slot == FirmwareStore.Slot.SGB_CART) "SGB: картридж GB/GBC (.gb/.gbc)" else slot.fileName, fontWeight = FontWeight.SemiBold)
                                val status = when {
                                    installed[slot] == true -> "установлен"
                                    slot.hasBuiltInSupport() -> "есть эмуляция, файл необязателен"
                                    else -> "по запросу игры"
                                }
                                Text("${slot.sizeDescription()} • $status", fontSize = 11.sp)
                            }
                            TextButton(enabled = !busy && pending == null, onClick = {
                                pending = slot.name
                                picker.launch(arrayOf("*/*"))
                            }) { Text(if (installed[slot] == true) "Заменить" else "Импорт") }
                        }
                    }
                    Text("Файлы хранятся только внутри BitPrism16. Для применения перезапусти игру.", fontSize = 11.sp)
                }
            },
            confirmButton = { TextButton(enabled = !busy && pending == null, onClick = { show = false }) { Text(if (busy) "Импорт…" else "Готово") } }
        )
    }
}
