package com.bitprism16

import android.app.ActivityManager
import android.content.Intent
import android.os.Build
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog as WindowDialog
import androidx.lifecycle.DefaultLifecycleObserver
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.lifecycleScope
import com.bitprism16.scanner.DuoCartridge
import com.bitprism16.scanner.ScannedRom
import kotlinx.coroutines.*
import java.io.File
import java.security.MessageDigest

/** Only an exact cartridge match can select a remembered engine. ZIP names are display data. */
internal class MdLauncher(
    private val host: ComponentActivity,
    private val gx: (ScannedRom) -> Unit
) : DefaultLifecycleObserver {
    private val choices = host.getSharedPreferences("md_engine_v1", 0)
    private val playerIds by lazy {
        host.assets.open("db/md_player_072.txt").bufferedReader().use { it.readLines().toSet() }
    }
    private val supported get() = Build.VERSION.SDK_INT >= 30 &&
        host.getSystemService(ActivityManager::class.java).deviceConfigurationInfo.reqGlEsVersion >= 0x30000
    private data class Cart(val rom: ScannedRom, val file: File, val key: String, val known: Boolean)
    private var pending by mutableStateOf<Cart?>(null)
    private var busy by mutableStateOf(false)

    init { host.lifecycle.addObserver(this) }

    override fun onDestroy(owner: LifecycleOwner) { discard() }

    private fun discard() {
        pending?.file?.delete()
        pending = null
    }

    private fun message(text: String) = Toast.makeText(host, text, Toast.LENGTH_LONG).show()

    fun openLibrary() {
        if (!supported) message("MD Companion требует Android 11 и OpenGL ES 3.0. Доступен GX Wide.")
        else launch(null)
    }

    private fun launch(cart: Cart?): Boolean = try {
        val intent = Intent().setClassName(host, "app.mdcompanion.host.MainActivity")
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        if (cart != null) {
            val name = cart.rom.fileName.substringAfterLast('/').substringAfterLast('\\')
            intent.putExtra("cart", cart.file.name)
            intent.putExtra("title", name.substringBeforeLast('.').take(140) + ".md")
        }
        host.startActivity(intent)
        true
    } catch (_: RuntimeException) {
        message("Не удалось открыть MD Companion. Можно выбрать GX Wide.")
        false
    }

    fun select(rom: ScannedRom, forceChoice: Boolean) {
        if (busy || pending != null) return
        if (!supported) {
            if (forceChoice) openLibrary() else gx(rom)
            return
        }
        busy = true
        host.lifecycleScope.launch {
            var temp: File? = null
            try {
                val cart = withContext(Dispatchers.IO) {
                    val stage = requireNotNull(host.contentResolver.openInputStream(requireNotNull(rom.uri))).use {
                        DuoCartridge.withRom(it, rom.archived, host.cacheDir) { entry, data ->
                            require(DuoCartridge.system(entry ?: rom.fileName) == "MD")
                            DuoCartridge.stage(data, "MD", host.cacheDir, host.filesDir)
                        }
                    }
                    temp = stage.file
                    val hash = MessageDigest.getInstance("SHA-1")
                    stage.file.inputStream().use { stream ->
                        val bytes = ByteArray(65536)
                        while (true) {
                            val n = stream.read(bytes)
                            if (n < 0) break
                            hash.update(bytes, 0, n)
                        }
                    }
                    val id = hash.digest().joinToString("") { "%02x".format(it) }
                    Cart(rom, stage.file, stage.saveDir.name, id in playerIds)
                }
                if (!host.lifecycle.currentState.isAtLeast(Lifecycle.State.STARTED)) return@launch
                pending = cart
                temp = null
                if (!forceChoice) when (choices.getString(cart.key, null)) {
                    "player" -> choose(cart, true, true)
                    "gx" -> choose(cart, false, true)
                }
            } catch (e: CancellationException) {
                throw e
            } catch (_: Exception) {
                message("Не удалось прочитать картридж MD. Проверьте доступ и размер до 16 МиБ.")
            } finally {
                temp?.delete()
                busy = false
            }
        }
    }

    private fun choose(cart: Cart, player: Boolean, save: Boolean) {
        if (pending !== cart) return
        if (player) {
            if (!launch(cart)) return
            pending = null // The private host opens and unlinks the staged file.
        } else {
            discard()
            gx(cart.rom)
        }
        val edit = choices.edit()
        if (save) edit.putString(cart.key, if (player) "player" else "gx") else edit.remove(cart.key)
        edit.apply()
    }

    @Composable fun Dialog() {
        if (busy) WindowDialog(onDismissRequest = {}) { CircularProgressIndicator() }
        val cart = pending ?: return
        var save by remember(cart) { mutableStateOf(choices.contains(cart.key)) }
        WindowDialog(onDismissRequest = ::discard) {
            Surface(shape = MaterialTheme.shapes.large) {
                Column(Modifier.fillMaxWidth().verticalScroll(rememberScrollState()).padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Text(cart.rom.fileName, style = MaterialTheme.typography.titleMedium, maxLines = 2)
                    Text(if (cart.known) "Есть профиль MD Companion. Для старых сохранений BitPrism выберите GX Wide."
                         else "Для этой версии рекомендуем GX Wide. Профиль MD Companion не подтверждён.")
                    Text("У каждого ядра свои слоты и сохранения.", style = MaterialTheme.typography.bodySmall)
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Checkbox(checked = save, onCheckedChange = { save = it })
                        Text("Запомнить для этого ROM")
                    }
                    for (player in listOf(cart.known, !cart.known)) {
                        val label = if (player) "MD Companion 0.72 · игровые страницы" else "GX Wide · Prism Deck"
                        Button(onClick = { choose(cart, player, save) }, modifier = Modifier.fillMaxWidth()) { Text(label) }
                    }
                    TextButton(onClick = ::discard) { Text("Отмена") }
                }
            }
        }
    }
}

/** Android persists one SAF grant per UID, even though the libraries run in separate processes. */
object LibraryGrants {
    private fun flag(context: android.content.Context, uri: String, owner: String): File {
        val key = MessageDigest.getInstance("SHA-256").digest(uri.toByteArray()).joinToString("") { "%02x".format(it) }
        return File(context.noBackupFilesDir, "tree-$owner-$key")
    }

    @JvmStatic fun rememberFolder(context: android.content.Context, uri: String, owner: String) {
        runCatching { flag(context, uri, owner).createNewFile() }
    }

    @JvmStatic fun releaseRead(context: android.content.Context, uri: String, owner: String) {
        flag(context, uri, owner).delete()
        val other = if (owner == "md") "bp" else "md"
        if (!flag(context, uri, other).exists()) {
            runCatching { context.contentResolver.releasePersistableUriPermission(
                android.net.Uri.parse(uri), Intent.FLAG_GRANT_READ_URI_PERMISSION) }
        }
    }
}
