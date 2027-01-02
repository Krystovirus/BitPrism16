package com.bitprism16.bridge

import android.content.res.AssetManager
import android.view.Surface

object NativeEngine {
    external fun nativeDuoStatus(): Int
    init {
        System.loadLibrary("bitprism_engine")
    }

    const val DOMAIN_WRAM  = 0
    const val DOMAIN_SRAM  = 1
    const val DOMAIN_VRAM  = 2
    const val DOMAIN_OAM   = 3
    const val DOMAIN_CGRAM = 4

    const val BTN_UP     = 1 shl 0
    const val BTN_DOWN   = 1 shl 1
    const val BTN_LEFT   = 1 shl 2
    const val BTN_RIGHT  = 1 shl 3
    const val BTN_A      = 1 shl 4
    const val BTN_B      = 1 shl 5
    const val BTN_X      = 1 shl 6
    const val BTN_Y      = 1 shl 7
    const val BTN_L      = 1 shl 8
    const val BTN_R      = 1 shl 9
    const val BTN_START  = 1 shl 10
    const val BTN_SELECT = 1 shl 11

    fun initRenderer(
        assetManager: AssetManager,
        useCustomDriver: Boolean = false,
        hookLibDir: String = "",
        customDriverDir: String = "",
        customDriverName: String = ""
    ): Boolean = nativeInitRenderer(
        assetManager, useCustomDriver, hookLibDir, customDriverDir, customDriverName
    )

    fun attachSurface(surface: Surface): Boolean = nativeAttachSurface(surface)
    fun resizeSurface(width: Int, height: Int) = nativeResizeSurface(width, height)
    fun detachSurface() = nativeDetachSurface()

    fun launchSession(
        pluginSoPath: String,
        romBytes: ByteArray?,
        romPath: String,
        saveDir: String,
        dualScreenActive: Boolean
    ): Boolean = nativeLaunchSession(pluginSoPath, romBytes, romPath, saveDir, dualScreenActive)

    fun lastLaunchFirmwareError(): String = nativeLastLaunchFirmwareError()
    private external fun nativeLastLaunchFirmwareError(): String

    fun stopSession() = nativeStopSession()
    fun resetSession() = nativeResetSession()
    fun updateInput(buttons: Int, stickX: Short = 0, stickY: Short = 0) = nativeUpdateInput(buttons, stickX, stickY)
    fun setOption(key: String, value: String) = nativeSetOption(key, value)
    fun readMemory(domain: Int, address: Int, size: Int): ByteArray? = nativeReadMemory(domain, address, size)
    fun writeMemory(domain: Int, address: Int, data: ByteArray): Boolean = nativeWriteMemory(domain, address, data)
    fun getDriverLabel(): String = nativeGetDriverLabel()
    fun getActiveRuntimeName(): String = nativeGetActiveRuntimeName()
    fun exportSaveData(): ByteArray? = nativeExportSaveData()
    fun importSaveData(data: ByteArray): Boolean = nativeImportSaveData(data)

    /** [generation,width,height,ARGB pixels...] or null if unchanged; zero dimensions invalidate. */
    external fun nativeCopySecondaryFrame(lastGeneration: Long): IntArray?

    /** Latest primary frame dimensions packed as width << 16 | height; 0 until available. */
    external fun nativeGetPrimarySize(): Int

    private external fun nativeInitRenderer(
        assetManager: AssetManager,
        useCustomDriver: Boolean,
        hookLibDir: String,
        customDriverDir: String,
        customDriverName: String
    ): Boolean

    private external fun nativeAttachSurface(surface: Surface): Boolean
    private external fun nativeResizeSurface(width: Int, height: Int)
    private external fun nativeDetachSurface()

    private external fun nativeLaunchSession(
        pluginSoPath: String,
        romBytes: ByteArray?,
        romPath: String,
        saveDir: String,
        dualScreenActive: Boolean
    ): Boolean

    private external fun nativeStopSession()
    private external fun nativeResetSession()
    private external fun nativeUpdateInput(buttons: Int, stickX: Short, stickY: Short)
    private external fun nativeSetOption(key: String, value: String)
    private external fun nativeReadMemory(domain: Int, address: Int, size: Int): ByteArray?
    private external fun nativeWriteMemory(domain: Int, address: Int, data: ByteArray): Boolean
    private external fun nativeGetDriverLabel(): String
    private external fun nativeGetActiveRuntimeName(): String
    private external fun nativeExportSaveData(): ByteArray?
    private external fun nativeImportSaveData(data: ByteArray): Boolean
}
