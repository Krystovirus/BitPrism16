package com.bitprism16

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import com.bitprism16.scanner.DuoCartridge
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Job
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.lifecycle.lifecycleScope
import com.bitprism16.driver.GpuDriverManager
import com.bitprism16.firmware.FirmwareStore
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

    private val scopes = listOf("ALL", "NES", "SNES") + DuoCartridge.systems
    private val trees by lazy { getSharedPreferences("library_trees_v1", MODE_PRIVATE) }
    private var pickerScope = "ALL"
    private val scopedRoms = mutableMapOf<String, List<ScannedRom>>()
    private val scans = mutableMapOf<String, Job>()
    private val romList = mutableStateListOf<ScannedRom>()
    private val firmwareRequest = mutableStateOf<String?>(null)

    private fun consumeFirmwareRequest(intent: Intent) {
        firmwareRequest.value = intent.getStringExtra("firmware_request_slot")
            ?.takeIf { name -> FirmwareStore.Slot.values().any { it.name == name } }
        intent.removeExtra("firmware_request_slot")
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        consumeFirmwareRequest(intent)
    }

    private val driverLabel = mutableStateOf("System Vulkan • Turnip Ready")

    private val folderPicker = registerForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri ->
        if (uri == null) return@registerForActivityResult
        val scope = pickerScope
        try {
            contentResolver.takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION)
        } catch (_: SecurityException) {
            Toast.makeText(this, "Не удалось получить доступ к папке", Toast.LENGTH_LONG).show()
            return@registerForActivityResult
        }
        LibraryGrants.rememberFolder(this, uri.toString(), "bp")
        val prev = trees.getString(scope, null)
        trees.edit().putString(scope, uri.toString()).apply()
        if (prev != null && prev != uri.toString() && scopes.none { trees.getString(it, null) == prev }) {
            LibraryGrants.releaseRead(this, prev, "bp")
        }
        scan(scope, uri)
    }

    private fun scan(scope: String, uri: Uri) {
        scans[scope]?.cancel()
        scopedRoms.remove(scope)
        updateLibrary()
        scans[scope] = lifecycleScope.launch {
            try {
                scopedRoms[scope] = romScanner.scanTree(uri, scope)
                updateLibrary()
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                Toast.makeText(this@MainActivity, "Не удалось открыть папку $scope. Выбери её снова.", Toast.LENGTH_LONG).show()
            }
        }
    }

    private fun updateLibrary() {
        val indexed = scopes.flatMap { scopedRoms[it].orEmpty() }
        romList.clear()
        romList.add(buildDemoSandboxCard())
        romList.addAll(indexed.distinctBy { it.uri }.sortedBy { it.identification.matchedGame?.title ?: it.fileName })
    }

    override fun onSaveInstanceState(outState: Bundle) {
        outState.putString("pickerScope", pickerScope)
        super.onSaveInstanceState(outState)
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
        consumeFirmwareRequest(intent)
        driverManager = GpuDriverManager(this)
        romIdentifier = RomIdentifier.fromAssets(this)
        romScanner = RomFolderScanner(this, romIdentifier)

        driverManager.getSelectedDriver()?.let {
            driverLabel.value = "Turnip: ${it.name}"
        }
        pickerScope = savedInstanceState?.getString("pickerScope")?.takeIf { it in scopes } ?: "ALL"
        updateLibrary()
        scopes.forEach { scope -> trees.getString(scope, null)?.let {
            LibraryGrants.rememberFolder(this, it, "bp")
            scan(scope, Uri.parse(it))
        } }

        setContent {
            BitPrismTheme {
                LibraryScreen(
                    roms = romList.toList(),
                    driverLabel = driverLabel.value,
                    firmwareRequest = firmwareRequest.value,
                    onFirmwareRequestHandled = { firmwareRequest.value = null },
                    onSelectRomFolder = { scope ->
                        pickerScope = scope.takeIf { it in scopes } ?: "ALL"
                        folderPicker.launch(trees.getString(pickerScope, null)?.let { Uri.parse(it) })
                    },
                    onImportTurnipDriver = { turnipPicker.launch(arrayOf("application/zip", "*/*")) },
                    onMdPlayer = { md.openLibrary() },
                    onMdChoose = { md.select(it, true) },
                    onLaunchRom = { rom, forceEmulator ->
                        if (rom.identification.system == "MD") md.select(rom, false)
                        else play(rom, forceEmulator)
                    }
                )
                md.Dialog()
            }
        }
    }

    private val md by lazy { MdLauncher(this) { play(it, true) } }

    private fun play(rom: ScannedRom, forceEmulator: Boolean) {
        val gameId = rom.identification.matchedGame?.id
        val pluginSoName = DuoCartridge.launchPlugin(
            rom.identification.system, gameId, rom.isBuiltInDemo, forceEmulator
        )
        val defaultCompanion = if (rom.identification.system in DuoCartridge.systems) {
            null
        } else if (rom.identification.system == "NES") {
            "profiles/nes_universal_companion.json"
        } else {
            "profiles/demo_prism_sandbox_companion.json"
        }
        val intent = Intent(this, GameActivity::class.java).apply {
            putExtra("rom_title", rom.identification.matchedGame?.title ?: rom.fileName)
            putExtra("rom_file_name", rom.fileName)
            putExtra("archived",rom.archived)
            putExtra("rom_uri", rom.uri?.toString() ?: "")
            putExtra("rom_system", rom.identification.system)
            putExtra("plugin_so_name", pluginSoName)
            putExtra("companion_profile", rom.identification.matchedGame?.companionProfile ?: defaultCompanion)
        }
        startActivity(intent)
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
