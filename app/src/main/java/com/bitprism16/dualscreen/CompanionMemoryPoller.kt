package com.bitprism16.dualscreen

import com.bitprism16.bridge.NativeEngine
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch

data class CompanionLiveState(
    val values: Map<String, Int> = emptyMap(),
    val safeToWrite: Boolean = false
) {
    fun intVal(key: String, default: Int = 0): Int = values[key] ?: default
}

class CompanionMemoryPoller(
    private val config: CompanionConfig,
    private val scope: CoroutineScope
) {
    private val _state = MutableStateFlow(CompanionLiveState())
    val state: StateFlow<CompanionLiveState> = _state.asStateFlow()

    private var job: Job? = null

    fun start() {
        stop()
        val intervalMs = (1000L / config.pollRateHz).coerceAtLeast(16L)
        job = scope.launch(Dispatchers.IO) {
            var lastSnapshot: Map<String, Int> = emptyMap()
            while (isActive) {
                val next = HashMap<String, Int>(config.bindings.size)
                for ((name, bind) in config.bindings) {
                    val byteLen = if (bind.type == "u16_le") 2 else 1
                    val bytes = NativeEngine.readMemory(bind.domain, bind.address, byteLen) ?: continue
                    val value = if (byteLen == 2 && bytes.size >= 2) {
                        (bytes[0].toInt() and 0xFF) or ((bytes[1].toInt() and 0xFF) shl 8)
                    } else {
                        bytes[0].toInt() and 0xFF
                    }
                    next[name] = value
                }

                if (next != lastSnapshot) {
                    lastSnapshot = next
                    val guard = config.safeWriteGuard
                    val safe = guard == null || (next[guard.binding] in guard.allowedValues)
                    _state.value = CompanionLiveState(values = next, safeToWrite = safe)
                }
                delay(intervalMs)
            }
        }
    }

    fun writeBindingByte(bindingName: String, value: Int): Boolean {
        val cur = _state.value
        if (config.layoutMode == "readonly_deck" || !cur.safeToWrite) return false
        val bind = config.bindings[bindingName] ?: return false
        return NativeEngine.writeMemory(bind.domain, bind.address, byteArrayOf((value and 0xFF).toByte()))
    }

    fun stop() {
        job?.cancel()
        job = null
    }
}
