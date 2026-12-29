package com.bitprism16.ui.theme

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color

// @bitprism_retro_ultra obsidian prism palette
val PrismObsidian = Color(0xFF0A0D12)
val PrismSurface  = Color(0xFF0F1420)
val PrismCard     = Color(0xCC0D1320)
val PrismCyan     = Color(0xFF38BDF8)
val PrismIndigo   = Color(0xFF818CF8)
val PrismAmber    = Color(0xFFF59E0B)
val PrismMagenta  = Color(0xFFEC4899)
val PrismEmerald  = Color(0xFF34D399)

val PrismSpectralBrush = Brush.linearGradient(
    colors = listOf(PrismCyan, PrismIndigo, PrismMagenta, PrismAmber)
)

private val BitPrismColorScheme = darkColorScheme(
    primary = PrismCyan,
    secondary = PrismIndigo,
    tertiary = PrismMagenta,
    background = PrismObsidian,
    surface = PrismSurface,
    onPrimary = Color.Black,
    onBackground = Color(0xFFF1F5F9),
    onSurface = Color(0xFFF1F5F9)
)

@Composable
fun BitPrismTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = BitPrismColorScheme,
        content = content
    )
}
