package com.bitprism16.ui.overlay

/** Native dimensions are published by the runtime, never inferred from the requested wide mode. */
data class DuoPrimaryFrame(val width: Int, val height: Int) {
    val aspectRatio: Float get() = width.toFloat() / height

    companion object {
        fun originalAspect(system: String): Float =
            when(system) { "MD" -> 320f/224f; "SMS" -> 256f/192f; "GBA" -> 240f/160f; else -> 160f/144f }

        fun unpack(system: String, packed: Int): DuoPrimaryFrame? {
            val width = packed ushr 16
            val height = packed and 0xFFFF
            return when (system) {
                "GB", "GBC" -> if ((width == 160 || width == 256) && height == 144) DuoPrimaryFrame(width, height) else null
                "GBA" -> if (height == 160 && (width == 240 || width == 284)) DuoPrimaryFrame(width, height) else null
                "MD","GG","SMS" -> if(width in 1..512 && height in 1..240) DuoPrimaryFrame(width,height) else null
                else -> null
            }
        }

        fun validWideMode(mode: String): Boolean = mode in setOf("auto", "extended", "4_3")
    }
}
