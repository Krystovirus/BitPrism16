package com.bitprism16

import android.content.Intent
import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.lifecycle.lifecycleScope
import com.bitprism16.driver.GpuDriverManager
import com.bitprism16.scanner.GameDbEntry
import com.bitprism16.scanner.MatchTier
import com.bitprism16.scanner.RomFolderScanner
import com.bitprism16.scanner.RomIdentifier
import com.bitprism16.scanner.RomIdentification
import com.bitprism16.scanner.ScannedRom
import com.bitprism16.ui.library.LibraryScreen
import com.bitprism16.ui.theme.BitPrismTheme
import kotlinx.coroutines.launch

class MainActivity : ComponentActivity() {
    private lateinit var driverManager: GpuDriverManager
    private lateinit var romIdentifier: RomIdentifier
    private lateinit var romScanner: RomFolderScanner

    private val romList = mutableStateListOf<ScannedRom>()
    private val driverLabel = mutableStateOf("System Vulkan • Turnip Ready")

    private val folderPicker = registerForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri ->
        if (uri != null) {
            runCatching {
                contentResolver.takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION)
            }
            lifecycleScope.launch {
                val scanned = romScanner.scanTree(uri)
                romList.clear()
                romList.add(buildDemoSandboxCard())
                romList.addAll(scanned)
                Toast.makeText(this@MainActivity, "Найдено ROM-ов: ${scanned.size}", Toast.LENGTH_SHORT).show()
            }
        }
    }

    private val turnipPicker = registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) {
            driverManager.importTurnipZip(uri)
                .onSuccess { drv ->
                    driverLabel.value = "Turnip: ${drv.name}"
                    Toast.makeText(this, "Драйвер импортирован: ${drv.name}", Toast.LENGTH_SHORT).show()
                }
                .onFailure { err ->
                    Toast.makeText(this, "Ошибка Turnip .zip: ${err.message}", Toast.LENGTH_LONG).show()
                }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        driverManager = GpuDriverManager(this)
        romIdentifier = RomIdentifier.fromAssets(this)
        romScanner = RomFolderScanner(this, romIdentifier)

        driverManager.getSelectedDriver()?.let {
            driverLabel.value = "Turnip: ${it.name}"
        }
        romList.add(buildDemoSandboxCard())

        setContent {
            BitPrismTheme {
                LibraryScreen(
                    roms = romList,
                    driverLabel = driverLabel.value,
                    onSelectRomFolder = { folderPicker.launch(null) },
                    onImportTurnipDriver = { turnipPicker.launch(arrayOf("application/zip", "*/*")) },
                    onLaunchRom = { rom, forceEmulator ->
                        val gameId = rom.identification.matchedGame?.id
                        val isTriforgeGame = gameId == "snes_zelda_alttp" || gameId == "nes_zelda_1" || gameId == "nes_zelda_2"
                        val pluginSoName = when {
                            rom.isBuiltInDemo -> "libtest_prism_plugin.so"
                            isTriforgeGame && !forceEmulator -> "libtriforge_plugin.so"
                            rom.identification.system == "SNES" -> "libbsnes_hd_plugin.so"
                            else -> "libfceumm_prism_plugin.so"
                        }
                        val defaultCompanion = if (rom.identification.system == "NES") {
                            "profiles/nes_universal_companion.json"
                        } else {
                            "profiles/demo_prism_sandbox_companion.json"
                        }
                        val intent = Intent(this, GameActivity::class.java).apply {
                            putExtra("rom_title", rom.identification.matchedGame?.title ?: rom.fileName)
                            putExtra("rom_file_name", rom.fileName)
                            putExtra("rom_uri", rom.uri?.toString() ?: "")
                            putExtra("rom_system", rom.identification.system)
                            putExtra("plugin_so_name", pluginSoName)
                            putExtra("companion_profile", rom.identification.matchedGame?.companionProfile ?: defaultCompanion)
                        }
                        startActivity(intent)
                    }
                )
            }
        }
    }

    private fun buildDemoSandboxCard(): ScannedRom {
        val db = GameDbEntry(
            id = "test_prism_sandbox",
            title = "Hyrule Bridge UHD Sandbox",
            system = "SNES",
            preferredRuntime = "native_sandbox",
            fallbackCore = "test_prism_plugin",
            companionProfile = "profiles/demo_prism_sandbox_companion.json",
            exactSha1 = emptySet(),
            snesInternalNames = emptyList(),
            nesSignatures = emptyList(),
            aliases = emptyList()
        )
        return ScannedRom(
            uri = null,
            fileName = "HyruleBridgeSandbox.bp16",
            identification = RomIdentification(
                fileName = "HyruleBridgeSandbox.bp16",
                system = "SNES",
                headerlessSha1 = "sandbox",
                prgSha1 = null,
                snesInternalName = "BITPRISM SANDBOX",
                nesMapper = null,
                nesPrgBytes = null,
                nesChrBytes = null,
                matchTier = MatchTier.EXACT_HASH,
                matchedGame = db,
                isModOrTranslation = false
            ),
            isBuiltInDemo = true
        )
    }
}
