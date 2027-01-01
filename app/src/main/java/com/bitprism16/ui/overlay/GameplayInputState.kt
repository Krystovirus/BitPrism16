package com.bitprism16.ui.overlay

/** Connection and held-key bookkeeping, separated from Android listeners and the visible overlay. */
class GameplayInputState {
    var touchMask = 0
    private var controllers = emptySet<Int>()
    private val digitalMasks = mutableMapOf<Int, Int>()
    private var stickDevice: Int? = null
    var stickX: Short = 0
        private set
    var stickY: Short = 0
        private set

    val controllerConnected get() = controllers.isNotEmpty()
    val hardwareMask get() = digitalMasks.values.fold(0) { all, mask -> all or mask }

    fun reconcileControllers(ids: Set<Int>) {
        if (controllers != ids) touchMask = 0
        (controllers - ids).forEach(::removeDevice)
        controllers = ids.toSet()
    }

    fun removeDevice(id: Int) {
        digitalMasks.remove(id)
        if (stickDevice == id) {
            stickX = 0
            stickY = 0
            stickDevice = null
        }
    }

    fun key(id: Int, bit: Int, down: Boolean) {
        val old = digitalMasks[id] ?: 0
        val next = if (down) old or bit else old and bit.inv()
        if (next == 0) digitalMasks.remove(id) else digitalMasks[id] = next
    }

    fun stick(id: Int, x: Short, y: Short) {
        stickDevice = id
        stickX = x
        stickY = y
    }

    fun releaseAll() {
        touchMask = 0
        digitalMasks.clear()
        stickDevice = null
        stickX = 0
        stickY = 0
    }

    fun wantsTouch(manualEnabled: Boolean, menuOpen: Boolean): Boolean =
        manualEnabled && !controllerConnected && !menuOpen

    companion object {
        // InputDevice.SOURCE_GAMEPAD / SOURCE_JOYSTICK. DPAD-only, mouse, touchscreen,
        // keyboard, and virtual keyboard devices must not hide touch controls.
        fun isController(sources: Int, virtual: Boolean): Boolean =
            !virtual && (sources and 0x401 == 0x401 || sources and 0x1000010 == 0x1000010)
    }
}
