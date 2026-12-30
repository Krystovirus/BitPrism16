package com.bitprism16

import android.net.Uri
import android.os.Bundle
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
    private var physicalButtonsMask = 0
    private var touchButtonsMask = 0
    private var sessionStarted = false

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

        overlayState = overlayState.copy(
            driverLabel = NativeEngine.getDriverLabel(),
            romTitle = romTitle,
            isNesSession = (romSystem == "NES"),
            isFdsDisk = romFileName.endsWith(".fds", ignoreCase = true),
            supportsSaveStates = (pluginSoName == "libfceumm_prism_plugin.so")
        )

        val fallbackProfile = if (romSystem == "NES") {
            "profiles/nes_universal_companion.json"
        } else {
            "profiles/demo_prism_sandbox_companion.json"
        }
        val profilePath = intent.getStringExtra("companion_profile") ?: fallbackProfile
        companionConfig = runCatching { CompanionConfig.fromAsset(this, profilePath) }.getOrNull()

        dualScreenManager = DualScreenManager(this) { active ->
            overlayState = overlayState.copy(dualScreenActive = active, hideHud = active)
            NativeEngine.setOption("dual_screen_active", if (active) "1" else "0")
        }

        setContent {
            BitPrismTheme {
                Box(modifier = Modifier.fillMaxSize().background(Color.Black)) {
                    AndroidView(
                        modifier = Modifier.fillMaxSize(),
                        factory = { ctx ->
                            SurfaceView(ctx).apply {
                                holder.addCallback(object : SurfaceHolder.Callback {
                                    override fun surfaceCreated(holder: SurfaceHolder) {
                                        NativeEngine.attachSurface(holder.surface)
                                        if (!sessionStarted) {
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

                    if (!overlayVisible && overlayState.touchControls) {
                        TouchControlsOverlay(
                            onTouchButtonsChanged = { tMask ->
                                touchButtonsMask = tMask
                                NativeEngine.updateInput(physicalButtonsMask or touchButtonsMask)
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
                                .clickable { overlayVisible = true }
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
                                overlayState = overlayState.copy(touchControls = show)
                            },
                            onSaveStateSlot = ::saveStateSlot,
                            onLoadStateSlot = ::loadStateSlot,
                            onFlipFdsDisk = ::flipFdsDisk,
                            onResetGame = ::resetCartridge,
                            onClose = { overlayVisible = false },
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
        overlayState = overlayState.copy(widescreenMode = mode)
        NativeEngine.setOption("widescreen_mode", mode)
    }

    private fun applyNesRegion(region: String) {
        overlayState = overlayState.copy(nesRegion = region, statusMessage = "Регион NES: ${region.uppercase()}")
        NativeEngine.setOption("nes_region", region)
    }

    private fun applyHideHud(on: Boolean) {
        overlayState = overlayState.copy(hideHud = on)
        NativeEngine.setOption("dual_screen_active", if (on) "1" else "0")
    }

    private fun saveStateSlot(slot: Int) {
        NativeEngine.setOption("save_state_slot", slot.toString())
        overlayState = overlayState.copy(statusMessage = "Слот #$slot сохранён")
    }

    private fun loadStateSlot(slot: Int) {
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
        val romBytes = if (romUriStr.isNotBlank()) {
            runCatching { contentResolver.openInputStream(Uri.parse(romUriStr))?.use { it.readBytes() } }.getOrNull()
        } else null
        val saveDir = File(filesDir, "saves").apply { mkdirs() }.absolutePath
        val logicalRomPath = romFileName.ifBlank { romUriStr }

        var activePluginSo = requestedPluginSo
        var ok = NativeEngine.launchSession(
            pluginSoPath = primaryPlugin,
            romBytes = romBytes,
            romPath = logicalRomPath,
            saveDir = saveDir,
            dualScreenActive = dualScreenManager.isDualScreenActive()
        )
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
        sessionStarted = ok
        overlayState = overlayState.copy(
            activeCoreLabel = NativeEngine.getActiveRuntimeName(),
            supportsSaveStates = (activePluginSo == "libfceumm_prism_plugin.so")
        )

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
            overlayVisible = !overlayVisible
            return true
        }
        val bit = mapKeyToBit(keyCode)
        if (bit != 0) {
            if (overlayState.touchControls) {
                overlayState = overlayState.copy(touchControls = false)
            }
            physicalButtonsMask = physicalButtonsMask or bit
            if (!overlayVisible) NativeEngine.updateInput(physicalButtonsMask or touchButtonsMask)
            return true
        }
        return super.onKeyDown(keyCode, event)
    }

    override fun onKeyUp(keyCode: Int, event: KeyEvent): Boolean {
        val bit = mapKeyToBit(keyCode)
        if (bit != 0) {
            physicalButtonsMask = physicalButtonsMask and bit.inv()
            NativeEngine.updateInput(physicalButtonsMask or touchButtonsMask)
            return true
        }
        return super.onKeyUp(keyCode, event)
    }

    override fun onGenericMotionEvent(event: MotionEvent): Boolean {
        if (!overlayVisible) {
            val sx = (event.getAxisValue(MotionEvent.AXIS_X) * 32767f).toInt().coerceIn(-32767, 32767).toShort()
            val sy = (event.getAxisValue(MotionEvent.AXIS_Y) * 32767f).toInt().coerceIn(-32767, 32767).toShort()
            NativeEngine.updateInput(physicalButtonsMask or touchButtonsMask, sx, sy)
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

    override fun onDestroy() {
        companionPoller?.stop()
        dualScreenManager.stop()
        NativeEngine.stopSession()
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
