package com.bitprism16

import android.app.AlertDialog
import android.content.Intent
import android.hardware.input.InputManager
import com.bitprism16.firmware.FirmwareStore
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.view.InputDevice
import com.bitprism16.ui.overlay.GameplayInputState
import android.os.Bundle
import android.widget.Toast
import androidx.compose.foundation.layout.aspectRatio
import com.bitprism16.dualscreen.DuoDeck
import com.bitprism16.dualscreen.MdProfile
import com.bitprism16.dualscreen.CompanionRevision
import com.bitprism16.scanner.DuoCartridge
import com.bitprism16.scanner.DuoWideCompatibility
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.lifecycle.lifecycleScope
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.repeatOnLifecycle
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import com.bitprism16.ui.overlay.DuoPrimaryFrame
import com.bitprism16.bridge.NativeEngine
import com.bitprism16.driver.GpuDriverManager
import com.bitprism16.dualscreen.CompanionConfig
import com.bitprism16.dualscreen.CompanionDashboardScreen
import com.bitprism16.dualscreen.CompanionMemoryPoller
import com.bitprism16.dualscreen.DualScreenManager
import com.bitprism16.ui.overlay.GameOverlayMenu
import com.bitprism16.ui.overlay.OverlayState
import com.bitprism16.ui.overlay.TouchControlsOverlay
import com.bitprism16.ui.theme.BitPrismTheme
import com.bitprism16.ui.theme.PrismCyan
import com.bitprism16.ui.theme.PrismObsidian
import java.io.File

class GameActivity : ComponentActivity() {
    private var overlayVisible by mutableStateOf(false)
    private var overlayState by mutableStateOf(OverlayState())
    private val input = GameplayInputState()
    private val controlPrefs by lazy { getSharedPreferences("gameplay_controls_v1", MODE_PRIVATE) }
    private val inputManager by lazy { getSystemService(InputManager::class.java) }
    private val deviceListener = object : InputManager.InputDeviceListener {
        override fun onInputDeviceAdded(deviceId: Int) = refreshControllers()
        override fun onInputDeviceChanged(deviceId: Int) {
            input.removeDevice(deviceId)
            refreshControllers()
        }
        override fun onInputDeviceRemoved(deviceId: Int) {
            input.removeDevice(deviceId)
            refreshControllers()
        }
    }

    private fun refreshControllers() {
        val ids = inputManager.inputDeviceIds.filter { id ->
            val device = inputManager.getInputDevice(id)
            device != null && GameplayInputState.isController(device.sources, device.isVirtual)
        }.toSet()
        input.reconcileControllers(ids)
        overlayState = overlayState.copy(controllerConnected = input.controllerConnected)
        sendInput()
    }

    private fun sendInput() {
        if (!sessionStarted) return
        if (overlayVisible) NativeEngine.updateInput(0)
        else NativeEngine.updateInput(input.hardwareMask or input.touchMask, input.stickX, input.stickY)
    }

    private fun setMenuOpen(open: Boolean) {
        if (open == overlayVisible) return
        input.releaseAll()
        overlayVisible = open
        sendInput()
    }
    private var sessionStarted = false
    private var launchFailed = false
    private var mdProfile: MdProfile? = null
    private var stagedDuo by mutableStateOf<DuoCartridge.Staged?>(null)
    private val wideCompatibility by lazy {
        runCatching {
            assets.open(DuoWideCompatibility.ASSET).bufferedReader().use {
                DuoWideCompatibility.fromCsv(it.readText())
            }
        }.getOrDefault(DuoWideCompatibility.EMPTY)
    }
    private val widePrefs by lazy { getSharedPreferences("duo_wide_preferences_v1", MODE_PRIVATE) }

    private var pendingSlot=0
    private fun applyDuoSetting(key:String,value:String) {
        val cart=stagedDuo ?: return
        val id=cart.saveDir.name
        when(key) {
            "palette" -> {
                if(value !in setOf("gbc","dmg","pocket","sgb")) return
                val file=android.util.AtomicFile(File(cart.saveDir,"palette.txt"))
                val written=runCatching {
                    val stream=file.startWrite()
                    try {stream.write(value.toByteArray()); file.finishWrite(stream)}
                    catch(e:Exception) {file.failWrite(stream); throw e}
                }.isSuccess
                overlayState=if(written) overlayState.copy(duoPalette=value,statusMessage="Палитра изменится при следующем запуске")
                    else overlayState.copy(statusMessage="Ошибка записи палитры")
            }
            "tap" -> {
                widePrefs.edit().putBoolean("tap/$id",value=="1").apply()
                overlayState=overlayState.copy(duoTap=value=="1")
                NativeEngine.setOption("duo_tap",value)
            }
            "water" -> {
                val index=value.toIntOrNull() ?: return
                if(index !in -1..3) return
                widePrefs.edit().putInt("water/$id",index).apply()
                overlayState=overlayState.copy(duoWater=index)
                NativeEngine.setOption("duo_water",value)
            }
        }
    }

    private fun observeDuoGeometry(system: String) {
        lifecycleScope.launch {
            repeatOnLifecycle(Lifecycle.State.STARTED) {
                while (isActive) {
                    if (sessionStarted) {
                        val status=NativeEngine.nativeDuoStatus()
                        if(overlayState.duoPlanes!=status/10) overlayState=overlayState.copy(duoPlanes=status/10)
                        if(pendingSlot!=0 && status%10!=1) {
                            val slot=kotlin.math.abs(pendingSlot)
                            val result=when {
                                status%10==0 && pendingSlot<0 -> "Слот $slot пуст, повреждён или несовместим"
                                status%10==0 -> "Ошибка записи слота $slot"
                                pendingSlot>0 -> "Слот $slot сохранён"
                                else -> "Слот $slot загружен"
                            }
                            pendingSlot=0
                            overlayState=overlayState.copy(statusMessage=result)
                            Toast.makeText(this@GameActivity,result,Toast.LENGTH_SHORT).show()
                        }
                        val frame = DuoPrimaryFrame.unpack(system, NativeEngine.nativeGetPrimarySize())
                        if (frame != null && frame != overlayState.duoPrimaryFrame) {
                            overlayState = overlayState.copy(duoPrimaryFrame = frame)
                        }
                    }
                    delay(80L)
                }
            }
        }
    }

    private lateinit var dualScreenManager: DualScreenManager
    private var companionPoller: CompanionMemoryPoller? = null
    private var companionConfig: CompanionConfig? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val driverMgr = GpuDriverManager(this)
        val selDrv = driverMgr.getSelectedDriver()
        NativeEngine.initRenderer(
            assetManager = assets,
            useCustomDriver = selDrv != null,
            hookLibDir = applicationInfo.nativeLibraryDir,
            customDriverDir = selDrv?.dirPath ?: "",
            customDriverName = selDrv?.libraryName ?: ""
        )

        val romTitle = intent.getStringExtra("rom_title") ?: "BitPrism16"
        val romFileName = intent.getStringExtra("rom_file_name") ?: romTitle
        val romUriStr = intent.getStringExtra("rom_uri") ?: ""
        val romSystem = intent.getStringExtra("rom_system") ?: "SNES"
        val pluginSoName = intent.getStringExtra("plugin_so_name") ?: "libtest_prism_plugin.so"

        val handheld = romSystem in DuoCartridge.systems
        if (handheld) {
            lifecycleScope.launch {
                var pending: DuoCartridge.Staged? = null
                try {
                    mdProfile = withContext(Dispatchers.IO) {
                        pending = requireNotNull(contentResolver.openInputStream(Uri.parse(romUriStr))).use {
                            DuoCartridge.withRom(it,intent.getBooleanExtra("archived",false),cacheDir) { entry,data ->
                                require(entry==null || (entry==romFileName && DuoCartridge.system(entry)==romSystem))
                                DuoCartridge.stage(data, romSystem, cacheDir, filesDir)
                            }
                        }
                        if (romSystem == "MD") {
                            try {
                                assets.open(MdProfile.ASSET).bufferedReader().useLines {
                                    MdProfile.identify(checkNotNull(pending).file, it)
                                }
                            } catch (_: java.io.IOException) { null }
                        } else null
                    }
                    val cart = checkNotNull(pending)
                    val prefKey = DuoWideCompatibility.preferenceKey(romSystem, cart.saveDir.name)
                    val mode = prefKey?.let { widePrefs.getString(it, null) }?.takeIf(DuoPrimaryFrame::validWideMode) ?: "auto"
                    val palette=runCatching { File(cart.saveDir,"palette.txt").readText() }.getOrNull()
                    overlayState = overlayState.copy(widescreenMode=mode,
                        duoTap=widePrefs.getBoolean("tap/"+cart.saveDir.name,true),
                        duoWater=widePrefs.getInt("water/"+cart.saveDir.name,-1),
                        duoPalette=palette?.takeIf{it in setOf("dmg","pocket","sgb")} ?: "gbc")
                    stagedDuo = cart
                    pending = null
                } catch (e: CancellationException) {
                    throw e
                } catch (e: Exception) {
                    Toast.makeText(this@GameActivity, "Не удалось открыть картридж $romSystem: ${e.message}", Toast.LENGTH_LONG).show()
                    finish()
                } finally {
                    pending?.file?.delete()
                }
            }
        }

        overlayState = overlayState.copy(
            touchControls = controlPrefs.getBoolean("touchEnabled", true),
            driverLabel = NativeEngine.getDriverLabel(),
            romTitle = romTitle,
            isNesSession = (romSystem == "NES"),
            duoSystem = romSystem.takeIf { handheld },
            duoWideCompatibility = if (handheld) wideCompatibility.find(romSystem, romFileName) else null,
            widescreenMode = "auto",
            isFdsDisk = romFileName.endsWith(".fds", ignoreCase = true),
            supportsSaveStates = handheld || (pluginSoName == "libfceumm_prism_plugin.so")
        )

        val fallbackProfile = if (romSystem == "NES") {
            "profiles/nes_universal_companion.json"
        } else {
            "profiles/demo_prism_sandbox_companion.json"
        }
        val profilePath = intent.getStringExtra("companion_profile") ?: fallbackProfile
        companionConfig = if (handheld) null else runCatching { CompanionConfig.fromAsset(this, profilePath) }.getOrNull()

        dualScreenManager = DualScreenManager(this) { active ->
            overlayState = overlayState.copy(dualScreenActive = active, hideHud = active)
            NativeEngine.setOption("dual_screen_active", if (active) "1" else "0")
        }

        refreshControllers()
        if (handheld) observeDuoGeometry(romSystem)

        setContent {
            BitPrismTheme {
                Box(modifier = Modifier.fillMaxSize().background(Color.Black)) {
                    if (handheld && stagedDuo == null) {
                        Text(text = "Открываю картридж…", color = Color.White, modifier = Modifier.align(Alignment.Center))
                    } else AndroidView(
                        modifier = if (handheld) Modifier.align(Alignment.Center)
                            .aspectRatio(overlayState.duoPrimaryFrame?.aspectRatio ?: DuoPrimaryFrame.originalAspect(romSystem))
                        else Modifier.fillMaxSize(),
                        factory = { ctx ->
                            SurfaceView(ctx).apply {
                                holder.addCallback(object : SurfaceHolder.Callback {
                                    override fun surfaceCreated(holder: SurfaceHolder) {
                                        NativeEngine.attachSurface(holder.surface)
                                        if (!sessionStarted && !launchFailed) {
                                            startNativeSession(romUriStr, romFileName, romSystem, pluginSoName)
                                        }
                                    }

                                    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
                                        NativeEngine.resizeSurface(width, height)
                                    }

                                    override fun surfaceDestroyed(holder: SurfaceHolder) {
                                        NativeEngine.detachSurface()
                                    }
                                })
                            }
                        }
                    )

                    if (!overlayVisible && overlayState.touchControls && !overlayState.controllerConnected) {
                        TouchControlsOverlay(
                            onTouchButtonsChanged = { tMask ->
                                input.touchMask = if (input.wantsTouch(overlayState.touchControls, overlayVisible)) tMask else 0
                                sendInput()
                            }
                        )
                    }

                    if (!overlayVisible) {
                        Text(
                            text = "▲ PRISM",
                            color = PrismCyan,
                            fontSize = 11.sp,
                            fontWeight = FontWeight.ExtraBold,
                            modifier = Modifier
                                .align(Alignment.TopStart)
                                .padding(12.dp)
                                .clip(RoundedCornerShape(8.dp))
                                .background(PrismObsidian.copy(alpha = 0.72f))
                                .border(1.dp, PrismCyan.copy(alpha = 0.55f), RoundedCornerShape(8.dp))
                                .clickable { setMenuOpen(true) }
                                .padding(horizontal = 10.dp, vertical = 5.dp)
                        )
                    }

                    if (overlayVisible) {
                        GameOverlayMenu(
                            state = overlayState,
                            onSelectGraphicsStyle = ::applyGraphicsStyle,
                            onSelectWidescreenMode = ::applyWidescreenMode,
                            onSelectNesRegion = ::applyNesRegion,
                            onTogglePbr = { on ->
                                overlayState = overlayState.copy(pbrNormals = on)
                                NativeEngine.setOption("pbr_normals", if (on) "1" else "0")
                            },
                            onToggleGi = { on ->
                                overlayState = overlayState.copy(radianceGi = on)
                                NativeEngine.setOption("radiance_gi", if (on) "1" else "0")
                            },
                            onToggleWater = { on ->
                                overlayState = overlayState.copy(waterSsr = on)
                                NativeEngine.setOption("water_ssr", if (on) "1" else "0")
                            },
                            onToggleHideHud = ::applyHideHud,
                            onToggleAudioMuted = { muted ->
                                overlayState = overlayState.copy(audioMuted = muted)
                                NativeEngine.setOption("audio_muted", if (muted) "1" else "0")
                            },
                            onToggleTouchControls = { show ->
                                controlPrefs.edit().putBoolean("touchEnabled", show).apply()
                                overlayState = overlayState.copy(touchControls = show)
                                input.touchMask = 0
                                sendInput()
                            },
                            onSaveStateSlot = ::saveStateSlot,
                            onLoadStateSlot = ::loadStateSlot,
                            onFlipFdsDisk = ::flipFdsDisk,
                            onResetGame = ::resetCartridge,
                            onClose = { setMenuOpen(false) },
                            onDuoSetting = ::applyDuoSetting,
                            onExitGame = { finish() }
                        )
                    }
                }
            }
        }
    }

    private fun applyGraphicsStyle(style: String) {
        val (preset, pbr, gi, water) = when (style) {
            "classic"   -> Quad("pure", false, false, false)
            "modern"    -> Quad("balanced", true, false, true)
            "modern_hd" -> Quad("balanced", true, true, true)
            else        -> Quad("ultra", true, true, true)
        }
        overlayState = overlayState.copy(
            graphicsStyle = style,
            preset = preset,
            pbrNormals = pbr,
            radianceGi = gi,
            waterSsr = water
        )
        NativeEngine.setOption("preset", preset)
        NativeEngine.setOption("pbr_normals", if (pbr) "1" else "0")
        NativeEngine.setOption("radiance_gi", if (gi) "1" else "0")
        NativeEngine.setOption("water_ssr", if (water) "1" else "0")
        NativeEngine.setOption("graphics_style", style)
    }

    private fun applyWidescreenMode(mode: String) {
        if (!DuoPrimaryFrame.validWideMode(mode)) return
        overlayState = overlayState.copy(widescreenMode = mode)
        val system = overlayState.duoSystem
        if (system == null) {
            NativeEngine.setOption("widescreen_mode", mode)
            return
        }
        stagedDuo?.let { cart ->
            DuoWideCompatibility.preferenceKey(system, cart.saveDir.name)?.let { key ->
                widePrefs.edit().apply {
                    if (mode == "auto") remove(key) else putString(key, mode)
                }.apply()
            }
        }
        NativeEngine.setOption("widescreen_mode", DuoWideCompatibility.runtimeMode(mode, overlayState.duoWideCompatibility))
    }

    private fun applyNesRegion(region: String) {
        overlayState = overlayState.copy(nesRegion = region, statusMessage = "Регион NES: ${region.uppercase()}")
        NativeEngine.setOption("nes_region", region)
    }

    private fun applyHideHud(on: Boolean) {
        // A handheld's actual companion surface must exist before moving any
        // game HUD pixels away from the authoritative primary frame. The
        // display callback restores normal rendering on detach/dismiss.
        val active = on && (overlayState.duoSystem == null || dualScreenManager.isDualScreenActive())
        overlayState = overlayState.copy(hideHud = active)
        NativeEngine.setOption("dual_screen_active", if (active) "1" else "0")
    }

    private fun duoSlot(request:Int) {
        if(pendingSlot!=0 || !sessionStarted) return
        pendingSlot=request
        overlayState=overlayState.copy(statusMessage=if(request>0) "Сохранение…" else "Загрузка…")
        NativeEngine.setOption(if(request>0) "save_state_slot" else "load_state_slot",kotlin.math.abs(request).toString())
    }

    private fun saveStateSlot(slot: Int) {
        if(overlayState.duoSystem!=null) return duoSlot(slot)
        NativeEngine.setOption("save_state_slot", slot.toString())
        overlayState = overlayState.copy(statusMessage = "Слот #$slot сохранён")
    }

    private fun loadStateSlot(slot: Int) {
        if(overlayState.duoSystem!=null) return duoSlot(-slot)
        NativeEngine.setOption("load_state_slot", slot.toString())
        overlayState = overlayState.copy(statusMessage = "Слот #$slot загружен")
    }

    private fun flipFdsDisk() {
        NativeEngine.setOption("fds_flip_disk", "1")
        overlayState = overlayState.copy(statusMessage = "FDS: сторона диска переключена")
    }

    private fun resetCartridge() {
        NativeEngine.resetSession()
        overlayState = overlayState.copy(statusMessage = "Картридж перезапущен")
    }

    private fun startNativeSession(
        romUriStr: String,
        romFileName: String,
        romSystem: String,
        requestedPluginSo: String
    ) {
        val primaryPlugin = File(applicationInfo.nativeLibraryDir, requestedPluginSo).absolutePath
        val handheld = romSystem in DuoCartridge.systems
        val cart = stagedDuo
        if (handheld && cart == null) return
        val romBytes = if (!handheld && romUriStr.isNotBlank()) {
            runCatching { contentResolver.openInputStream(Uri.parse(romUriStr))?.use {
                DuoCartridge.withRom(it,intent.getBooleanExtra("archived",false),cacheDir) { entry,data ->
                    require(entry==null || entry==romFileName)
                    DuoCartridge.readBounded(data)
                }
            } }.getOrNull()
        } else null
        val saveDir = cart?.saveDir?.absolutePath ?: File(filesDir, "saves").apply { mkdirs() }.absolutePath
        val logicalRomPath = cart?.file?.absolutePath ?: romFileName.ifBlank { romUriStr }

        var activePluginSo = requestedPluginSo
        var ok = NativeEngine.launchSession(
            pluginSoPath = primaryPlugin,
            romBytes = romBytes,
            romPath = logicalRomPath,
            saveDir = saveDir,
            dualScreenActive = dualScreenManager.isDualScreenActive()
        )
        val initialFirmwareDiagnostic = if (!ok) NativeEngine.lastLaunchFirmwareError() else ""
        // Automatic fallback: SNES ROMs fall back to bsnes-hd; NES/Dendy/FDS ROMs fall back to FCEUmm Prism!
        if (!ok && romSystem == "SNES" && requestedPluginSo != "libbsnes_hd_plugin.so") {
            activePluginSo = "libbsnes_hd_plugin.so"
            val fallbackPlugin = File(applicationInfo.nativeLibraryDir, activePluginSo).absolutePath
            ok = NativeEngine.launchSession(
                pluginSoPath = fallbackPlugin,
                romBytes = romBytes,
                romPath = logicalRomPath,
                saveDir = saveDir,
                dualScreenActive = dualScreenManager.isDualScreenActive()
            )
        } else if (!ok && romSystem == "NES" && requestedPluginSo != "libfceumm_prism_plugin.so") {
            activePluginSo = "libfceumm_prism_plugin.so"
            val fallbackPlugin = File(applicationInfo.nativeLibraryDir, activePluginSo).absolutePath
            ok = NativeEngine.launchSession(
                pluginSoPath = fallbackPlugin,
                romBytes = romBytes,
                romPath = logicalRomPath,
                saveDir = saveDir,
                dualScreenActive = dualScreenManager.isDualScreenActive()
            )
        }
        if (!ok) {
            launchFailed = true
            val required = FirmwareStore.requestedSlots(initialFirmwareDiagnostic + "\n" + NativeEngine.lastLaunchFirmwareError())
            val dialog = AlertDialog.Builder(this).setTitle("Не удалось запустить $romSystem")
            if (required.isNotEmpty()) {
                val names = required.joinToString("\n") { "${it.fileName} (${it.sizeDescription()})" }
                dialog.setMessage("Для этой игры нужны локальные файлы:\n$names\n\nИмпортируй свои легально полученные файлы и запусти игру заново.")
                    .setPositiveButton("Импорт firmware") { _, _ ->
                        startActivity(Intent(this, MainActivity::class.java).apply {
                            addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP or Intent.FLAG_ACTIVITY_SINGLE_TOP)
                            putExtra("firmware_request_slot", required.first().name)
                        })
                        finish()
                    }
                    .setNegativeButton("В библиотеку") { _, _ -> finish() }
            } else {
                dialog.setMessage("Ядро не смогло открыть картридж. Проверь файл и выбранное ядро.")
                    .setPositiveButton("В библиотеку") { _, _ -> finish() }
            }
            dialog.setOnCancelListener { finish() }.show()
            return
        }
        if (ok && romSystem == "NES" && requestedPluginSo == "libtriforge_plugin.so" &&
            activePluginSo == "libfceumm_prism_plugin.so") {
            runOnUiThread {
                Toast.makeText(this, "Для этой версии не запустился нативный режим Triforge. Игра открыта в ядре NES (FCEUmm).", Toast.LENGTH_LONG).show()
            }
        }
        sessionStarted = ok
        sendInput()
        overlayState = overlayState.copy(
            activeCoreLabel = NativeEngine.getActiveRuntimeName(),
            supportsSaveStates = handheld || (activePluginSo == "libfceumm_prism_plugin.so")
        )

        if (handheld) {
            NativeEngine.setOption("duo_tap",if(overlayState.duoTap) "1" else "0")
            NativeEngine.setOption("duo_water",overlayState.duoWater.toString())
            applyGraphicsStyle(overlayState.graphicsStyle)
            applyWidescreenMode(overlayState.widescreenMode)
            dualScreenManager.start {
                BitPrismTheme {
                    DuoDeck(overlayState,::applyGraphicsStyle,::applyWidescreenMode,::applyDuoSetting,
                        ::saveStateSlot,::loadStateSlot,mdProfile)
                }
            }
            return
        }

        val standardCore = (romSystem == "NES" && activePluginSo == "libfceumm_prism_plugin.so") ||
            (romSystem == "SNES" && activePluginSo == "libbsnes_hd_plugin.so")
        if (standardCore && romBytes != null && !overlayState.isFdsDisk) {
            val verified = runCatching {
                val path = assets.open(CompanionRevision.ASSET).bufferedReader().useLines {
                    CompanionRevision.find(romSystem, romBytes, it)
                }
                path?.let { CompanionConfig.fromAsset(this, it) }
            }.getOrNull()
            if (verified != null) companionConfig = verified
        }
        companionConfig?.let { cfg ->
            val poller = CompanionMemoryPoller(cfg, lifecycleScope).also { it.start() }
            companionPoller = poller
            dualScreenManager.start {
                BitPrismTheme {
                    CompanionDashboardScreen(
                        config = cfg,
                        poller = poller,
                        state = overlayState,
                        onSelectGraphicsStyle = ::applyGraphicsStyle,
                        onSelectWidescreenMode = ::applyWidescreenMode,
                        onSelectNesRegion = ::applyNesRegion,
                        onToggleHideHud = ::applyHideHud,
                        onSaveStateSlot = ::saveStateSlot,
                        onLoadStateSlot = ::loadStateSlot,
                        onFlipFdsDisk = ::flipFdsDisk,
                        onResetGame = ::resetCartridge
                    )
                }
            }
        }
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean {
        if (keyCode == KeyEvent.KEYCODE_BUTTON_MODE || keyCode == KeyEvent.KEYCODE_MENU || keyCode == KeyEvent.KEYCODE_BACK) {
            if (event.repeatCount == 0) setMenuOpen(!overlayVisible)
            return true
        }
        val bit = mapKeyToBit(keyCode)
        if (bit != 0) {
            if (!overlayVisible) {
                input.key(event.deviceId, bit, true)
                sendInput()
            }
            return true
        }
        return super.onKeyDown(keyCode, event)
    }

    override fun onKeyUp(keyCode: Int, event: KeyEvent): Boolean {
        val bit = mapKeyToBit(keyCode)
        if (bit != 0) {
            input.key(event.deviceId, bit, false)
            sendInput()
            return true
        }
        return super.onKeyUp(keyCode, event)
    }

    override fun onGenericMotionEvent(event: MotionEvent): Boolean {
        if (!overlayVisible && event.isFromSource(InputDevice.SOURCE_JOYSTICK) && event.action == MotionEvent.ACTION_MOVE) {
            val sx = (event.getAxisValue(MotionEvent.AXIS_X) * 32767f).toInt().coerceIn(-32767, 32767).toShort()
            val sy = (event.getAxisValue(MotionEvent.AXIS_Y) * 32767f).toInt().coerceIn(-32767, 32767).toShort()
            input.stick(event.deviceId, sx, sy)
            sendInput()
            return true
        }
        return super.onGenericMotionEvent(event)
    }

    private fun mapKeyToBit(keyCode: Int): Int = when (keyCode) {
        KeyEvent.KEYCODE_DPAD_UP    -> NativeEngine.BTN_UP
        KeyEvent.KEYCODE_DPAD_DOWN  -> NativeEngine.BTN_DOWN
        KeyEvent.KEYCODE_DPAD_LEFT  -> NativeEngine.BTN_LEFT
        KeyEvent.KEYCODE_DPAD_RIGHT -> NativeEngine.BTN_RIGHT
        KeyEvent.KEYCODE_BUTTON_A   -> NativeEngine.BTN_A
        KeyEvent.KEYCODE_BUTTON_B   -> NativeEngine.BTN_B
        KeyEvent.KEYCODE_BUTTON_X   -> NativeEngine.BTN_X
        KeyEvent.KEYCODE_BUTTON_Y   -> NativeEngine.BTN_Y
        KeyEvent.KEYCODE_BUTTON_L1  -> NativeEngine.BTN_L
        KeyEvent.KEYCODE_BUTTON_R1  -> NativeEngine.BTN_R
        KeyEvent.KEYCODE_BUTTON_START -> NativeEngine.BTN_START
        KeyEvent.KEYCODE_BUTTON_SELECT -> NativeEngine.BTN_SELECT
        else -> 0
    }

    override fun onStart() {
        super.onStart()
        inputManager.registerInputDeviceListener(deviceListener, Handler(Looper.getMainLooper()))
        refreshControllers()
        dualScreenManager.resume()
    }

    override fun onStop() {
        inputManager.unregisterInputDeviceListener(deviceListener)
        input.releaseAll()
        sendInput()
        dualScreenManager.pause()
        super.onStop()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (!hasFocus) {
            input.releaseAll()
            sendInput()
        }
    }

    override fun onDestroy() {
        companionPoller?.stop()
        dualScreenManager.stop()
        NativeEngine.stopSession()
        stagedDuo?.file?.delete()
        NativeEngine.detachSurface()
        super.onDestroy()
    }

    private data class Quad(
        val preset: String,
        val pbr: Boolean,
        val gi: Boolean,
        val water: Boolean
    )
}
