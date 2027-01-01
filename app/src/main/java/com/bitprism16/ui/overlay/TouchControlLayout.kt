package com.bitprism16.ui.overlay

import kotlin.math.min

/** All values are dp in the inner overlay bounds. */
data class TouchControlLayout(
    val shoulderWidth: Float,
    val keySize: Float,
    val diamondGap: Float,
    val centerBottom: Float,
    val clusterBottom: Float
) {
    companion object {
        fun fit(width: Float, height: Float): TouchControlLayout {
            val stacked = width < 440f
            val clusterBottom = if (stacked) 52f else 0f
            val availableHeight = height - 90f - clusterBottom - 8f
            val groupWidth = if (stacked) (width - 8f) / 2f else (width - 168f) / 2f
            val key = min(52f, min(availableHeight / 3f, groupWidth / 2.4f)).coerceAtLeast(24f)
            return TouchControlLayout(
                shoulderWidth = min(176f, width * .42f),
                keySize = key,
                diamondGap = key * .4f,
                centerBottom = 0f,
                clusterBottom = clusterBottom
            )
        }
    }
}
