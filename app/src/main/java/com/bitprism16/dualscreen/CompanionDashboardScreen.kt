package com.bitprism16.dualscreen

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bitprism16.R
import com.bitprism16.ui.theme.PrismAmber
import com.bitprism16.ui.theme.PrismCard
import com.bitprism16.ui.theme.PrismCyan
import com.bitprism16.ui.theme.PrismEmerald
import com.bitprism16.ui.theme.PrismIndigo
import com.bitprism16.ui.theme.PrismMagenta
import com.bitprism16.ui.theme.PrismObsidian

@Composable
fun CompanionDashboardScreen(
    config: CompanionConfig,
    poller: CompanionMemoryPoller
) {
    val live by poller.state.collectAsState()
    val haptic = LocalHapticFeedback.current
    var zoomLevel by remember { mutableIntStateOf(2) }
    var darkWorld by remember { mutableStateOf(false) }

    val hpMax = (live.intVal("hp_max", 128) * 0.125f).toInt().coerceIn(1, 20)
    val hpCur = live.intVal("hp_current", 116) * 0.125f
    val magic = (live.intVal("magic", 96) / 128f).coerceIn(0f, 1f)
    val rupees = live.intVal("rupees", 482)
    val equipped = live.intVal("equipped_item", 3)
    val px = (live.intVal("player_x", 2048) / 4095f).coerceIn(0.05f, 0.95f)
    val py = (live.intVal("player_y", 2048) / 4095f).coerceIn(0.05f, 0.95f)

    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(PrismObsidian)
            .padding(12.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        // Top live WRAM telemetry strip
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(10.dp))
                .background(PrismCard)
                .border(1.dp, PrismCyan.copy(alpha = 0.35f), RoundedCornerShape(10.dp))
                .padding(horizontal = 12.dp, vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween
        ) {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Image(
                    painter = painterResource(id = R.drawable.bitprism_icon_badge),
                    contentDescription = "BitPrism16",
                    contentScale = ContentScale.Crop,
                    modifier = Modifier
                        .size(22.dp)
                        .clip(RoundedCornerShape(6.dp))
                )
                Box(
                    modifier = Modifier
                        .size(8.dp)
                        .clip(CircleShape)
                        .background(PrismCyan)
                )
                Text(
                    text = "COMPANION LIVE • ${config.pollRateHz}Hz WRAM",
                    color = PrismCyan,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.Bold
                )
                Text(
                    text = if (live.safeToWrite) "SAFE GUARD OK" else "LOCKED",
                    color = if (live.safeToWrite) PrismEmerald else PrismAmber,
                    fontSize = 10.sp,
                    fontWeight = FontWeight.SemiBold
                )
            }

            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                Text(
                    text = "♥ %.1f/%d".format(hpCur, hpMax),
                    color = Color(0xFFFB7185),
                    fontSize = 12.sp,
                    fontWeight = FontWeight.Bold
                )
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    Text("MP", color = PrismEmerald, fontSize = 10.sp, fontWeight = FontWeight.Bold)
                    Box(
                        modifier = Modifier
                            .width(58.dp)
                            .height(8.dp)
                            .clip(RoundedCornerShape(4.dp))
                            .background(Color(0xFF1E293B))
                    ) {
                        Box(
                            modifier = Modifier
                                .fillMaxHeight()
                                .fillMaxWidth(magic)
                                .background(Brush.horizontalGradient(listOf(PrismEmerald, PrismCyan)))
                        )
                    }
                }
                Text(
                    text = "◆ $rupees",
                    color = PrismAmber,
                    fontSize = 12.sp,
                    fontWeight = FontWeight.ExtraBold
                )
            }
        }

        // Split Body: Interactive Map (left) + Touch Quick-Equip Grid (right)
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .weight(1f),
            horizontalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            // Interactive World Map Panel
            Box(
                modifier = Modifier
                    .weight(1.05f)
                    .fillMaxHeight()
                    .clip(RoundedCornerShape(12.dp))
                    .background(Color(0xFF070B12))
                    .border(1.dp, PrismIndigo.copy(alpha = 0.35f), RoundedCornerShape(12.dp))
            ) {
                Canvas(modifier = Modifier.fillMaxSize()) {
                    val bg = if (darkWorld) Color(0xFF1E132B) else Color(0xFF10281F)
                    drawRect(bg)
                    // Stylized Hyrule zones + river
                    drawRect(
                        color = if (darkWorld) Color(0xFF3E1C36) else Color(0xFF3B2B22),
                        topLeft = Offset(0f, 0f),
                        size = Size(size.width, size.height * 0.24f)
                    )
                    drawRect(
                        color = if (darkWorld) Color(0xFF4C1D45) else Color(0xFF334155),
                        topLeft = Offset(size.width * 0.42f, size.height * 0.34f),
                        size = Size(size.width * 0.16f, size.height * 0.18f)
                    )
                    drawOval(
                        color = if (darkWorld) Color(0xFF312E81) else Color(0xFF0369A1),
                        topLeft = Offset(size.width * 0.56f, size.height * 0.68f),
                        size = Size(size.width * 0.32f, size.height * 0.22f)
                    )
                    // Pulsing player WRAM beacon
                    val marker = Offset(size.width * px, size.height * py)
                    drawCircle(PrismCyan.copy(alpha = 0.28f), radius = 16.dp.toPx() * (zoomLevel * 0.5f), center = marker)
                    drawCircle(PrismCyan, radius = 6.dp.toPx(), center = marker)
                    drawCircle(Color.White, radius = 3.dp.toPx(), center = marker)
                }

                Row(
                    modifier = Modifier
                        .align(Alignment.TopStart)
                        .padding(8.dp),
                    horizontalArrangement = Arrangement.spacedBy(6.dp)
                ) {
                    Text(
                        text = if (darkWorld) "DARK WORLD" else "LIGHT WORLD",
                        color = Color.White,
                        fontSize = 10.sp,
                        fontWeight = FontWeight.Bold,
                        modifier = Modifier
                            .clip(RoundedCornerShape(6.dp))
                            .background(PrismObsidian.copy(alpha = 0.85f))
                            .border(1.dp, if (darkWorld) PrismMagenta else PrismCyan, RoundedCornerShape(6.dp))
                            .clickable { darkWorld = !darkWorld }
                            .padding(horizontal = 8.dp, vertical = 4.dp)
                    )
                }

                Row(
                    modifier = Modifier
                        .align(Alignment.TopEnd)
                        .padding(8.dp),
                    horizontalArrangement = Arrangement.spacedBy(4.dp)
                ) {
                    listOf(1, 2, 4).forEach { z ->
                        val active = (zoomLevel == z)
                        Text(
                            text = "${z}x",
                            color = if (active) Color.White else Color(0xFF94A3B8),
                            fontSize = 10.sp,
                            fontWeight = FontWeight.Bold,
                            modifier = Modifier
                                .clip(RoundedCornerShape(6.dp))
                                .background(if (active) PrismCyan.copy(alpha = 0.3f) else PrismObsidian.copy(alpha = 0.8f))
                                .border(1.dp, if (active) PrismCyan else Color(0xFF334155), RoundedCornerShape(6.dp))
                                .clickable { zoomLevel = z }
                                .padding(horizontal = 7.dp, vertical = 3.dp)
                        )
                    }
                }
            }

            // Touch Quick-Equip Grid
            Column(
                modifier = Modifier
                    .weight(1f)
                    .fillMaxHeight()
                    .clip(RoundedCornerShape(12.dp))
                    .background(PrismCard)
                    .border(1.dp, PrismIndigo.copy(alpha = 0.3f), RoundedCornerShape(12.dp))
                    .padding(10.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Text(
                    text = "QUICK-EQUIP (ТАЧ БЕЗ ПАУЗЫ)",
                    color = Color(0xFFCBD5E1),
                    fontSize = 10.sp,
                    fontWeight = FontWeight.Bold
                )
                LazyVerticalGrid(
                    columns = GridCells.Fixed(3),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalArrangement = Arrangement.spacedBy(8.dp),
                    modifier = Modifier.weight(1f)
                ) {
                    items(config.quickEquipSlots) { slot ->
                        val owned = live.intVal(slot.ownedBinding, 1) > 0
                        val selected = equipped == slot.writeValue
                        val borderBrush = if (selected) {
                            Brush.linearGradient(listOf(PrismCyan, PrismIndigo, PrismMagenta))
                        } else {
                            Brush.linearGradient(listOf(Color(0xFF334155), Color(0xFF1E293B)))
                        }
                        Box(
                            modifier = Modifier
                                .height(64.dp)
                                .clip(RoundedCornerShape(10.dp))
                                .background(if (selected) Color(0xFF121C30) else Color(0xFF0C111C))
                                .border(if (selected) 1.5.dp else 1.dp, borderBrush, RoundedCornerShape(10.dp))
                                .clickable(enabled = owned && live.safeToWrite) {
                                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                                    poller.writeBindingByte("equipped_item", slot.writeValue)
                                }
                                .padding(6.dp),
                            contentAlignment = Alignment.Center
                        ) {
                            Text(
                                text = slot.label,
                                color = if (!owned) Color(0xFF475569) else if (selected) PrismCyan else Color(0xFFE2E8F0),
                                fontSize = 11.sp,
                                fontWeight = if (selected) FontWeight.ExtraBold else FontWeight.SemiBold
                            )
                        }
                    }
                }
            }
        }
    }
}
