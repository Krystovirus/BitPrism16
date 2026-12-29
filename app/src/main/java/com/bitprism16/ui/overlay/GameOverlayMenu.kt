package com.bitprism16.ui.overlay

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bitprism16.R
import com.bitprism16.ui.theme.PrismAmber
import com.bitprism16.ui.theme.PrismCyan
import com.bitprism16.ui.theme.PrismEmerald
import com.bitprism16.ui.theme.PrismIndigo
import com.bitprism16.ui.theme.PrismMagenta
import com.bitprism16.ui.theme.PrismObsidian

data class OverlayState(
    val preset: String = "ultra",
    val pbrNormals: Boolean = true,
    val radianceGi: Boolean = true,
    val waterSsr: Boolean = true,
    val hideHud: Boolean = false,
    val audioMuted: Boolean = false,
    val touchControls: Boolean = true,
    val activeCoreLabel: String = "BitPrism Core",
    val driverLabel: String = "System Vulkan",
    val dualScreenActive: Boolean = false
)

@Composable
fun GameOverlayMenu(
    state: OverlayState,
    onSelectPreset: (String) -> Unit,
    onTogglePbr: (Boolean) -> Unit,
    onToggleGi: (Boolean) -> Unit,
    onToggleWater: (Boolean) -> Unit,
    onToggleHideHud: (Boolean) -> Unit,
    onToggleAudioMuted: (Boolean) -> Unit,
    onToggleTouchControls: (Boolean) -> Unit,
    onClose: () -> Unit,
    onExitGame: () -> Unit
) {
    Column(
        modifier = Modifier
            .width(320.dp)
            .fillMaxHeight()
            .background(PrismObsidian.copy(alpha = 0.88f))
            .border(
                width = 1.dp,
                brush = Brush.verticalGradient(listOf(PrismCyan, PrismIndigo, PrismMagenta, PrismAmber)),
                shape = RoundedCornerShape(topEnd = 14.dp, bottomEnd = 14.dp)
            )
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Image(
                    painter = painterResource(id = R.drawable.bitprism_icon_badge),
                    contentDescription = "BitPrism16",
                    contentScale = ContentScale.Crop,
                    modifier = Modifier
                        .size(24.dp)
                        .clip(RoundedCornerShape(6.dp))
                )
                Text(
                    text = "PRISM OVERLAY",
                    color = Color.White,
                    fontSize = 14.sp,
                    fontWeight = FontWeight.Black,
                    letterSpacing = 2.sp
                )
            }
            Text(
                text = "✕",
                color = PrismCyan,
                fontSize = 16.sp,
                fontWeight = FontWeight.Bold,
                modifier = Modifier
                    .clickable { onClose() }
                    .padding(horizontal = 6.dp, vertical = 2.dp)
            )
        }

        // Preset selector: Pure / Balanced / Prism Ultra
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(10.dp))
                .background(Color(0xFF111827))
                .padding(4.dp),
            horizontalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            listOf("pure" to "Pure", "balanced" to "Balanced", "ultra" to "Prism Ultra").forEach { (key, label) ->
                val active = state.preset == key
                Text(
                    text = label,
                    color = if (active) Color.White else Color(0xFF94A3B8),
                    fontSize = 11.sp,
                    fontWeight = FontWeight.Bold,
                    modifier = Modifier
                        .weight(1f)
                        .clip(RoundedCornerShape(7.dp))
                        .background(
                            if (active) Brush.horizontalGradient(listOf(PrismCyan.copy(alpha = 0.35f), PrismMagenta.copy(alpha = 0.30f)))
                            else Brush.horizontalGradient(listOf(Color.Transparent, Color.Transparent))
                        )
                        .border(1.dp, if (active) PrismCyan else Color.Transparent, RoundedCornerShape(7.dp))
                        .clickable { onSelectPreset(key) }
                        .padding(vertical = 7.dp),
                    maxLines = 1
                )
            }
        }

        OverlayToggle("UHD PBR Auto-Normals", state.pbrNormals, onTogglePbr)
        OverlayToggle("2D Radiance Cascades GI", state.radianceGi, onToggleGi)
        OverlayToggle("Water SSR Reflections", state.waterSsr, onToggleWater)
        OverlayToggle("Hide Top HUD (BG3)", state.hideHud, onToggleHideHud)
        OverlayToggle("Сенсорный геймпад", state.touchControls, onToggleTouchControls)
        OverlayToggle("Mute AAudio Synth", state.audioMuted, onToggleAudioMuted)

        Spacer(modifier = Modifier.weight(1f))

        Column(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(10.dp))
                .background(Color(0xFF0F172A))
                .padding(10.dp),
            verticalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            Text("Core: ${state.activeCoreLabel}", color = PrismAmber, fontSize = 10.sp, fontWeight = FontWeight.Bold)
            Text("GPU: ${state.driverLabel}", color = PrismCyan, fontSize = 10.sp, fontWeight = FontWeight.SemiBold)
            Text(
                text = if (state.dualScreenActive) "2nd Screen: LIVE (FLAG_NOT_FOCUSABLE)" else "2nd Screen: Not detected",
                color = if (state.dualScreenActive) PrismEmerald else Color(0xFF94A3B8),
                fontSize = 10.sp
            )
        }

        Text(
            text = "Выйти в библиотеку",
            color = Color(0xFFFCA5A5),
            fontSize = 12.sp,
            fontWeight = FontWeight.Bold,
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(8.dp))
                .background(Color(0xFF3F121D))
                .border(1.dp, Color(0xFFEF4444).copy(alpha = 0.5f), RoundedCornerShape(8.dp))
                .clickable { onExitGame() }
                .padding(vertical = 9.dp, horizontal = 12.dp)
        )
    }
}

@Composable
private fun OverlayToggle(label: String, checked: Boolean, onChange: (Boolean) -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(8.dp))
            .background(Color(0xFF111827).copy(alpha = 0.72f))
            .padding(horizontal = 10.dp, vertical = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween
    ) {
        Text(text = label, color = Color(0xFFE2E8F0), fontSize = 11.sp, fontWeight = FontWeight.Medium)
        Switch(
            checked = checked,
            onCheckedChange = onChange,
            colors = SwitchDefaults.colors(
                checkedThumbColor = Color.White,
                checkedTrackColor = PrismCyan
            )
        )
    }
}
