package com.bitprism16.dualscreen

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.rememberScrollState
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
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bitprism16.R
import com.bitprism16.ui.overlay.OverlayState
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
    poller: CompanionMemoryPoller,
    state: OverlayState,
    onSelectGraphicsStyle: (String) -> Unit,
    onSelectWidescreenMode: (String) -> Unit,
    onSelectNesRegion: (String) -> Unit,
    onToggleHideHud: (Boolean) -> Unit,
    onSaveStateSlot: (Int) -> Unit,
    onLoadStateSlot: (Int) -> Unit,
    onFlipFdsDisk: () -> Unit,
    onResetGame: () -> Unit
) {
    val live by poller.state.collectAsState()
    val haptic = LocalHapticFeedback.current
    val readOnly = config.layoutMode == "readonly_deck"
    val isZeldaMode = config.layoutMode == "zelda_map"
    var showDeckTab by remember(config.gameId) { mutableStateOf(!isZeldaMode) }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(PrismObsidian)
            .padding(12.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        // Top live WRAM telemetry & mode strip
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
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                modifier = Modifier.weight(1f)
            ) {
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
                    text = if (isZeldaMode) "COMPANION LIVE • ${config.pollRateHz}Hz WRAM" else state.romTitle,
                    color = PrismCyan,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.Bold,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis
                )
                if (isZeldaMode) {
                    Text(
                        text = if (live.safeToWrite) "SAFE GUARD OK" else "LOCKED",
                        color = if (live.safeToWrite) PrismEmerald else PrismAmber,
                        fontSize = 10.sp,
                        fontWeight = FontWeight.SemiBold
                    )
                }
            }

            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                if (isZeldaMode) {
                    val hpMax = (live.intVal("hp_max", 128) * 0.125f).toInt().coerceIn(1, 20)
                    val hpCur = live.intVal("hp_current", 116) * 0.125f
                    val magic = (live.intVal("magic", 96) / 128f).coerceIn(0f, 1f)
                    val rupees = live.intVal("rupees", 482)

                    Text("♥ %.1f/%d".format(hpCur, hpMax), color = Color(0xFFFB7185), fontSize = 12.sp, fontWeight = FontWeight.Bold)
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                        Text("MP", color = PrismEmerald, fontSize = 10.sp, fontWeight = FontWeight.Bold)
                        Box(
                            modifier = Modifier
                                .width(52.dp)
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
                    Text("◆ $rupees", color = PrismAmber, fontSize = 12.sp, fontWeight = FontWeight.ExtraBold)

                    Text(
                        text = if (showDeckTab) "🗺 MAP & EQUIP" else "🎛 PRISM DECK",
                        color = Color.White,
                        fontSize = 10.sp,
                        fontWeight = FontWeight.ExtraBold,
                        modifier = Modifier
                            .clip(RoundedCornerShape(6.dp))
                            .background(PrismIndigo.copy(alpha = 0.35f))
                            .border(1.dp, PrismCyan, RoundedCornerShape(6.dp))
                            .clickable { showDeckTab = !showDeckTab }
                            .padding(horizontal = 8.dp, vertical = 4.dp)
                    )
                } else if (config.telemetryBadges.isNotEmpty() && !readOnly) {
                    config.telemetryBadges.forEach { badge ->
                        val raw = live.intVal(badge.key, 0)
                        val displayVal = (raw + badge.offset).coerceAtLeast(0)
                        Text(
                            text = "${badge.icon} ${badge.label}: $displayVal",
                            color = PrismAmber,
                            fontSize = 11.sp,
                            fontWeight = FontWeight.ExtraBold,
                            modifier = Modifier
                                .clip(RoundedCornerShape(6.dp))
                                .background(Color(0xFF0F172A))
                                .border(1.dp, PrismIndigo.copy(alpha = 0.45f), RoundedCornerShape(6.dp))
                                .padding(horizontal = 7.dp, vertical = 3.dp)
                        )
                    }
                } else {
                    Text(
                        text = state.activeCoreLabel,
                        color = PrismAmber,
                        fontSize = 10.sp,
                        fontWeight = FontWeight.ExtraBold
                    )
                }
            }
        }

        if (readOnly) {
            // Game state 8 is active play and 15 is pause in Super Metroid.
            // Avoid reporting its intro/demo inventory as player inventory.
            val ready = config.telemetryBadges.all { it.key in live.values } &&
                (config.gameId != "snes_ds_super_metroid" || live.values["scene"] in listOf(8,15)) &&
                !(!state.isNesSession && live.values.size > 1 && live.values.values.all { it == 0x55 })
            Row(
                Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                config.telemetryBadges.forEach { badge ->
                    val value = if (ready) (live.intVal(badge.key) + badge.offset).toString() else "—"
                    Text("${badge.label}  $value", color = PrismAmber, fontWeight = FontWeight.Bold,
                        fontSize = 14.sp, modifier = Modifier.background(PrismCard, RoundedCornerShape(8.dp))
                            .padding(horizontal = 10.dp, vertical = 6.dp))
                }
            }
        }

        if (isZeldaMode && !showDeckTab) {
            ZeldaMapAndEquipBody(
                config = config,
                live = live,
                onEquip = { writeVal ->
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    poller.writeBindingByte("equipped_item", writeVal)
                },
                modifier = Modifier.fillMaxWidth().weight(1f)
            )
        } else {
            UniversalPrismCommandDeckBody(
                state = state,
                onSelectGraphicsStyle = {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onSelectGraphicsStyle(it)
                },
                onSelectWidescreenMode = {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onSelectWidescreenMode(it)
                },
                onSelectNesRegion = {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onSelectNesRegion(it)
                },
                onToggleHideHud = onToggleHideHud,
                onSaveStateSlot = {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onSaveStateSlot(it)
                },
                onLoadStateSlot = {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onLoadStateSlot(it)
                },
                onFlipFdsDisk = {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onFlipFdsDisk()
                },
                onResetGame = {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onResetGame()
                },
                modifier = Modifier.fillMaxWidth().weight(1f)
            )
        }
    }
}

@Composable
private fun UniversalPrismCommandDeckBody(
    state: OverlayState,
    onSelectGraphicsStyle: (String) -> Unit,
    onSelectWidescreenMode: (String) -> Unit,
    onSelectNesRegion: (String) -> Unit,
    onToggleHideHud: (Boolean) -> Unit,
    onSaveStateSlot: (Int) -> Unit,
    onLoadStateSlot: (Int) -> Unit,
    onFlipFdsDisk: () -> Unit,
    onResetGame: () -> Unit,
    modifier: Modifier = Modifier
) {
    Row(
        modifier = modifier,
        horizontalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        // Left Panel: Prism Graphics + Smart 16:9 + Dendy/NTSC/PAL Region
        Column(
            modifier = Modifier
                .weight(1.15f)
                .fillMaxHeight()
                .clip(RoundedCornerShape(12.dp))
                .background(PrismCard)
                .border(1.dp, PrismCyan.copy(alpha = 0.32f), RoundedCornerShape(12.dp))
                .padding(12.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Text(
                text = "PRISM GRAPHICS & DISPLAY DECK",
                color = PrismCyan,
                fontSize = 10.sp,
                fontWeight = FontWeight.ExtraBold,
                letterSpacing = 1.2.sp
            )

            DeckChipRow(
                title = "РЕЖИМ ГРАФИКИ",
                items = listOf(
                    "classic"   to "Classic",
                    "modern"    to "Modern",
                    "modern_hd" to "Modern HD",
                    "uhd_3d"    to "UHD 3D"
                ),
                selected = state.graphicsStyle,
                accent = PrismCyan,
                onSelect = onSelectGraphicsStyle
            )

            DeckChipRow(
                title = "ЭКРАН / 16:9 WIDESCREEN",
                items = listOf(
                    "auto"     to "Smart 16:9",
                    "extended" to "Full 16:9",
                    "4_3"      to "4:3"
                ),
                selected = state.widescreenMode,
                accent = PrismAmber,
                onSelect = onSelectWidescreenMode
            )

            if (state.isNesSession) {
                DeckChipRow(
                    title = "СИСТЕМА / ЧАСТОТА",
                    items = listOf(
                        "auto"  to "Auto",
                        "ntsc"  to "NTSC 60Hz",
                        "dendy" to "Dendy 50Hz",
                        "pal"   to "PAL"
                    ),
                    selected = state.nesRegion,
                    accent = PrismEmerald,
                    onSelect = onSelectNesRegion
                )
            }

            Spacer(modifier = Modifier.weight(1f))

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Text(
                    text = if (state.hideHud) "HUD НА ВЕРХНЕМ ЭКРАНЕ: СКРЫТ" else "HUD НА ВЕРХНЕМ ЭКРАНЕ: ВИДЕН",
                    color = Color(0xFFCBD5E1),
                    fontSize = 10.sp,
                    fontWeight = FontWeight.Bold
                )
                Text(
                    text = if (state.hideHud) "ПОКАЗАТЬ" else "СКРЫТЬ",
                    color = PrismCyan,
                    fontSize = 10.sp,
                    fontWeight = FontWeight.ExtraBold,
                    modifier = Modifier
                        .clip(RoundedCornerShape(6.dp))
                        .background(PrismCyan.copy(alpha = 0.16f))
                        .border(1.dp, PrismCyan, RoundedCornerShape(6.dp))
                        .clickable { onToggleHideHud(!state.hideHud) }
                        .padding(horizontal = 10.dp, vertical = 4.dp)
                )
            }
        }

        // Right Panel: Save State Slots 1-3 + FDS Flip + Cartridge Reset
        Column(
            modifier = Modifier
                .weight(0.95f)
                .fillMaxHeight()
                .clip(RoundedCornerShape(12.dp))
                .background(PrismCard)
                .border(1.dp, PrismIndigo.copy(alpha = 0.35f), RoundedCornerShape(12.dp))
                .padding(12.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Text(
                text = "CARTRIDGE & SAVE STATE DECK",
                color = PrismAmber,
                fontSize = 10.sp,
                fontWeight = FontWeight.ExtraBold,
                letterSpacing = 1.2.sp
            )

            if (state.supportsSaveStates) {
                (1..3).forEach { slot ->
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .clip(RoundedCornerShape(9.dp))
                            .background(Color(0xFF0C111C))
                            .border(1.dp, Color(0xFF334155), RoundedCornerShape(9.dp))
                            .padding(horizontal = 10.dp, vertical = 8.dp),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        Text(
                            text = "SLOT $slot",
                            color = Color.White,
                            fontSize = 11.sp,
                            fontWeight = FontWeight.ExtraBold,
                            modifier = Modifier.width(52.dp)
                        )
                        Text(
                            text = "СОХРАНИТЬ",
                            color = PrismCyan,
                            fontSize = 10.sp,
                            fontWeight = FontWeight.ExtraBold,
                            textAlign = TextAlign.Center,
                            modifier = Modifier
                                .weight(1f)
                                .clip(RoundedCornerShape(6.dp))
                                .background(PrismCyan.copy(alpha = 0.16f))
                                .border(1.dp, PrismCyan.copy(alpha = 0.55f), RoundedCornerShape(6.dp))
                                .clickable { onSaveStateSlot(slot) }
                                .padding(vertical = 6.dp)
                        )
                        Text(
                            text = "ЗАГРУЗИТЬ",
                            color = PrismAmber,
                            fontSize = 10.sp,
                            fontWeight = FontWeight.ExtraBold,
                            textAlign = TextAlign.Center,
                            modifier = Modifier
                                .weight(1f)
                                .clip(RoundedCornerShape(6.dp))
                                .background(PrismAmber.copy(alpha = 0.16f))
                                .border(1.dp, PrismAmber.copy(alpha = 0.55f), RoundedCornerShape(6.dp))
                                .clickable { onLoadStateSlot(slot) }
                                .padding(vertical = 6.dp)
                        )
                    }
                }
            } else {
                Text(
                    text = "Автосохранение батарейки (.srm / .sav) активно для текущего нативного ядра.",
                    color = Color(0xFF94A3B8),
                    fontSize = 11.sp
                )
            }

            if (state.statusMessage.isNotBlank()) {
                Text(
                    text = state.statusMessage,
                    color = PrismEmerald,
                    fontSize = 10.sp,
                    fontWeight = FontWeight.Bold
                )
            }

            Spacer(modifier = Modifier.weight(1f))

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                if (state.isFdsDisk || state.isNesSession) {
                    Text(
                        text = "⇄ FDS ДИСК",
                        color = PrismMagenta,
                        fontSize = 11.sp,
                        fontWeight = FontWeight.ExtraBold,
                        textAlign = TextAlign.Center,
                        modifier = Modifier
                            .weight(1f)
                            .clip(RoundedCornerShape(8.dp))
                            .background(PrismMagenta.copy(alpha = 0.16f))
                            .border(1.dp, PrismMagenta.copy(alpha = 0.6f), RoundedCornerShape(8.dp))
                            .clickable { onFlipFdsDisk() }
                            .padding(vertical = 9.dp)
                    )
                }
                Text(
                    text = "↻ RESET",
                    color = PrismCyan,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.ExtraBold,
                    textAlign = TextAlign.Center,
                    modifier = Modifier
                        .weight(1f)
                        .clip(RoundedCornerShape(8.dp))
                        .background(PrismCyan.copy(alpha = 0.16f))
                        .border(1.dp, PrismCyan.copy(alpha = 0.6f), RoundedCornerShape(8.dp))
                        .clickable { onResetGame() }
                        .padding(vertical = 9.dp)
                )
            }
        }
    }
}

@Composable
private fun DeckChipRow(
    title: String,
    items: List<Pair<String, String>>,
    selected: String,
    accent: Color,
    onSelect: (String) -> Unit
) {
    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Text(text = title, color = Color(0xFF94A3B8), fontSize = 9.sp, fontWeight = FontWeight.Bold)
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(5.dp)
        ) {
            items.forEach { (key, label) ->
                val active = (selected == key)
                Text(
                    text = label,
                    color = if (active) Color.White else Color(0xFF94A3B8),
                    fontSize = 10.sp,
                    fontWeight = FontWeight.ExtraBold,
                    textAlign = TextAlign.Center,
                    maxLines = 1,
                    modifier = Modifier
                        .weight(1f)
                        .clip(RoundedCornerShape(8.dp))
                        .background(if (active) accent.copy(alpha = 0.28f) else Color(0xFF0C111C))
                        .border(if (active) 1.5.dp else 1.dp, if (active) accent else Color(0xFF334155), RoundedCornerShape(8.dp))
                        .clickable { onSelect(key) }
                        .padding(vertical = 8.dp, horizontal = 3.dp)
                )
            }
        }
    }
}

@Composable
private fun ZeldaMapAndEquipBody(
    config: CompanionConfig,
    live: CompanionLiveState,
    onEquip: (Int) -> Unit,
    modifier: Modifier = Modifier
) {
    var zoomLevel by remember { mutableIntStateOf(2) }
    var darkWorld by remember { mutableStateOf(false) }

    val equipped = live.intVal("equipped_item", 3)
    val px = (live.intVal("player_x", 2048) / 4095f).coerceIn(0.05f, 0.95f)
    val py = (live.intVal("player_y", 2048) / 4095f).coerceIn(0.05f, 0.95f)

    Row(
        modifier = modifier,
        horizontalArrangement = Arrangement.spacedBy(10.dp)
    ) {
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
                                onEquip(slot.writeValue)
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
