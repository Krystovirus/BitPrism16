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
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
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
import androidx.compose.ui.text.style.TextAlign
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
    val graphicsStyle: String = "uhd_3d", // classic | modern | modern_hd | uhd_3d
    val preset: String = "ultra",
    val pbrNormals: Boolean = true,
    val radianceGi: Boolean = true,
    val waterSsr: Boolean = true,
    val hideHud: Boolean = false,
    val audioMuted: Boolean = false,
    val touchControls: Boolean = true,
    val controllerConnected: Boolean = false,
    val widescreenMode: String = "auto",  // auto | extended | 4_3
    val nesRegion: String = "auto",       // auto | ntsc | dendy | pal
    val isNesSession: Boolean = false,
    val duoSystem: String? = null,
    val duoPalette: String = "gbc",
    val duoTap: Boolean = true,
    val duoWater: Int = -1,
    val duoPlanes: Int = 0,
    val duoPrimaryFrame: DuoPrimaryFrame? = null,
    val duoWideCompatibility: com.bitprism16.scanner.DuoWideCompatibility.Entry? = null,
    val isFdsDisk: Boolean = false,
    val supportsSaveStates: Boolean = false,
    val romTitle: String = "BitPrism16",
    val statusMessage: String = "",
    val activeCoreLabel: String = "BitPrism Core",
    val driverLabel: String = "System Vulkan",
    val dualScreenActive: Boolean = false
)

@Composable
fun GameOverlayMenu(
    state: OverlayState,
    onSelectGraphicsStyle: (String) -> Unit,
    onSelectWidescreenMode: (String) -> Unit,
    onSelectNesRegion: (String) -> Unit,
    onTogglePbr: (Boolean) -> Unit,
    onToggleGi: (Boolean) -> Unit,
    onToggleWater: (Boolean) -> Unit,
    onToggleHideHud: (Boolean) -> Unit,
    onToggleAudioMuted: (Boolean) -> Unit,
    onToggleTouchControls: (Boolean) -> Unit,
    onSaveStateSlot: (Int) -> Unit,
    onLoadStateSlot: (Int) -> Unit,
    onFlipFdsDisk: () -> Unit,
    onResetGame: () -> Unit,
    onClose: () -> Unit,
    onExitGame: () -> Unit,
    onDuoSetting: (String,String) -> Unit = { _,_ -> }
) {
    val scroll = rememberScrollState()

    Column(
        modifier = Modifier
            .width(340.dp)
            .fillMaxHeight()
            .background(PrismObsidian.copy(alpha = 0.90f))
            .border(
                width = 1.dp,
                brush = Brush.verticalGradient(listOf(PrismCyan, PrismIndigo, PrismMagenta, PrismAmber)),
                shape = RoundedCornerShape(topEnd = 14.dp, bottomEnd = 14.dp)
            )
            .padding(14.dp)
            .verticalScroll(scroll),
        verticalArrangement = Arrangement.spacedBy(9.dp)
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

        // 1-row quick switcher: Classic / Modern / Modern HD / UHD 3D
        SectionLabel("РЕЖИМ ГРАФИКИ")
        SegmentedRow(
            items = listOf(
                "classic"   to "Classic",
                "modern"    to "Modern",
                "modern_hd" to "Modern HD",
                "uhd_3d"    to "UHD 3D"
            ),
            selectedKey = state.graphicsStyle,
            accent = PrismCyan,
            onSelect = onSelectGraphicsStyle
        )

        if (state.isNesSession) {
            SectionLabel("ФОРМАТ 16:9 / WIDESCREEN")
            SegmentedRow(
                items = listOf(
                    "auto"     to "Smart 16:9",
                    "extended" to "Full 16:9",
                    "4_3"      to "4:3"
                ),
                selectedKey = state.widescreenMode,
                accent = PrismAmber,
                onSelect = onSelectWidescreenMode
            )

            SectionLabel("РЕГИОН / ТАЙМИНГ (DENDY / NTSC / PAL)")
            SegmentedRow(
                items = listOf(
                    "auto"  to "Auto",
                    "ntsc"  to "NTSC",
                    "dendy" to "Dendy",
                    "pal"   to "PAL"
                ),
                selectedKey = state.nesRegion,
                accent = PrismEmerald,
                onSelect = onSelectNesRegion
            )
        }

        state.duoSystem?.let { system ->
            if (system in com.bitprism16.scanner.DuoCartridge.sega) {
                SectionLabel("$system / GENESIS PLUS GX WIDE")
                if(system!="SMS") SegmentedRow(listOf("auto" to "Авто","4_3" to "Оригинал","extended" to "Wide"),
                    state.widescreenMode,PrismAmber,onSelectWidescreenMode)
                DuoSettings(state,onDuoSetting)
                return@let
            }
            val gba = system == "GBA"
            SectionLabel("$system / НАТИВНЫЙ WIDE")
            SegmentedRow(
                items = listOf(
                    "auto" to "Авто",
                    "extended" to "Native 16:9 · preview",
                    "4_3" to (if (gba) "Оригинал 3:2" else "Оригинал 10:9")
                ),
                selectedKey = state.widescreenMode,
                accent = PrismAmber,
                onSelect = onSelectWidescreenMode,
                labelLines = 2
            )
            Text(
                text = state.duoPrimaryFrame?.let { frame -> "Фактический кадр: ${frame.width} × ${frame.height}" }
                    ?: "Ожидается первый кадр",
                color = PrismCyan,
                fontSize = 10.sp
            )
            DuoSettings(state,onDuoSetting)
            val observed = state.duoWideCompatibility
            Text(
                text = observed?.let { "Таблица владельца: ${it.recommendation.label}. ${it.result}. ${it.edges}. Совпадение по названию, не CRC." }
                    ?: "Совпадения в таблице нет. Авто: оригинал, если нет нативного Wide-маркера.",
                color = Color(0xFF94A3B8),
                fontSize = 10.sp
            )
            Text(
                text = "Авто учитывает маркер ROM и рекомендацию «Включать». Ручной режим сохраняется для этого SHA-256.",
                color = Color(0xFF94A3B8),
                fontSize = 10.sp
            )
            if (com.bitprism16.scanner.DuoWideCompatibility.runtimeMode(state.widescreenMode, observed) == "extended") {
                Text(
                    text = if (gba) {
                        "Preview: на ROM без Wide-патча по краям возможны лишние тайлы и артефакты."
                    } else {
                        "Preview: края показывают дополнительные тайлы. Возможны артефакты; совместимость зависит от игры."
                    } + " Картинка не растягивается.",
                    color = PrismAmber,
                    fontSize = 10.sp
                )
            }
        }

        if (state.supportsSaveStates) {
            SectionLabel("БЫСТРЫЕ СОХРАНЕНИЯ (SLOTS 1–3)")
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                (1..3).forEach { slot ->
                    Column(
                        modifier = Modifier
                            .weight(1f)
                            .clip(RoundedCornerShape(8.dp))
                            .background(Color(0xFF0F172A))
                            .border(1.dp, PrismIndigo.copy(alpha = 0.45f), RoundedCornerShape(8.dp))
                            .padding(6.dp),
                        verticalArrangement = Arrangement.spacedBy(4.dp),
                        horizontalAlignment = Alignment.CenterHorizontally
                    ) {
                        Text("SLOT $slot", color = Color(0xFF94A3B8), fontSize = 9.sp, fontWeight = FontWeight.Bold)
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(4.dp)
                        ) {
                            Text(
                                text = "SAVE",
                                color = PrismCyan,
                                fontSize = 9.sp,
                                fontWeight = FontWeight.ExtraBold,
                                textAlign = TextAlign.Center,
                                modifier = Modifier
                                    .weight(1f)
                                    .clip(RoundedCornerShape(5.dp))
                                    .background(PrismCyan.copy(alpha = 0.16f))
                                    .clickable { onSaveStateSlot(slot) }
                                    .padding(vertical = 4.dp)
                            )
                            Text(
                                text = "LOAD",
                                color = PrismAmber,
                                fontSize = 9.sp,
                                fontWeight = FontWeight.ExtraBold,
                                textAlign = TextAlign.Center,
                                modifier = Modifier
                                    .weight(1f)
                                    .clip(RoundedCornerShape(5.dp))
                                    .background(PrismAmber.copy(alpha = 0.16f))
                                    .clickable { onLoadStateSlot(slot) }
                                    .padding(vertical = 4.dp)
                            )
                        }
                    }
                }
            }
        }

        if (state.statusMessage.isNotBlank()) {
            Text(
                text = state.statusMessage,
                color = PrismEmerald,
                fontSize = 10.sp,
                fontWeight = FontWeight.Bold
            )
        }

        OverlayToggle("UHD PBR Auto-Normals", state.pbrNormals, onTogglePbr)
        OverlayToggle("2D Radiance Cascades GI", state.radianceGi, onToggleGi)
        OverlayToggle("Water SSR Reflections", state.waterSsr, onToggleWater)
        OverlayToggle("Скрыть HUD (2-й экран)", state.hideHud, onToggleHideHud)
        OverlayToggle("Кнопки без геймпада", state.touchControls, onToggleTouchControls)
        if (state.controllerConnected) {
            Text("Геймпад подключён: сенсорные кнопки скрыты", color = PrismEmerald, fontSize = 10.sp)
        }
        OverlayToggle("Выключить звук (AAudio)", state.audioMuted, onToggleAudioMuted)

        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            if (state.isFdsDisk || state.isNesSession) {
                Text(
                    text = "⇄ FDS Диск",
                    color = PrismMagenta,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.Bold,
                    textAlign = TextAlign.Center,
                    modifier = Modifier
                        .weight(1f)
                        .clip(RoundedCornerShape(8.dp))
                        .background(PrismMagenta.copy(alpha = 0.14f))
                        .border(1.dp, PrismMagenta.copy(alpha = 0.5f), RoundedCornerShape(8.dp))
                        .clickable { onFlipFdsDisk() }
                        .padding(vertical = 7.dp)
                )
            }
            Text(
                text = "↻ Сброс",
                color = PrismCyan,
                fontSize = 11.sp,
                fontWeight = FontWeight.Bold,
                textAlign = TextAlign.Center,
                modifier = Modifier
                    .weight(1f)
                    .clip(RoundedCornerShape(8.dp))
                    .background(PrismCyan.copy(alpha = 0.14f))
                    .border(1.dp, PrismCyan.copy(alpha = 0.5f), RoundedCornerShape(8.dp))
                    .clickable { onResetGame() }
                    .padding(vertical = 7.dp)
            )
        }

        Spacer(modifier = Modifier.height(2.dp))

        Column(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(10.dp))
                .background(Color(0xFF0F172A))
                .padding(10.dp),
            verticalArrangement = Arrangement.spacedBy(3.dp)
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
            textAlign = TextAlign.Center,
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
private fun SectionLabel(text: String) {
    Text(
        text = text,
        color = Color(0xFF94A3B8),
        fontSize = 9.sp,
        fontWeight = FontWeight.ExtraBold,
        letterSpacing = 1.sp
    )
}

@Composable
private fun SegmentedRow(
    items: List<Pair<String, String>>,
    selectedKey: String,
    accent: Color,
    onSelect: (String) -> Unit,
    labelLines: Int = 1
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(10.dp))
            .background(Color(0xFF111827))
            .padding(3.dp),
        horizontalArrangement = Arrangement.spacedBy(3.dp)
    ) {
        items.forEach { (key, label) ->
            val active = selectedKey == key
            Text(
                text = label,
                color = if (active) Color.White else Color(0xFF94A3B8),
                fontSize = 10.sp,
                fontWeight = FontWeight.Bold,
                textAlign = TextAlign.Center,
                modifier = Modifier
                    .weight(1f)
                    .clip(RoundedCornerShape(7.dp))
                    .background(
                        if (active) Brush.horizontalGradient(listOf(accent.copy(alpha = 0.36f), PrismIndigo.copy(alpha = 0.30f)))
                        else Brush.horizontalGradient(listOf(Color.Transparent, Color.Transparent))
                    )
                    .border(1.dp, if (active) accent else Color.Transparent, RoundedCornerShape(7.dp))
                    .clickable { onSelect(key) }
                    .padding(vertical = 6.dp, horizontal = 2.dp),
                maxLines = labelLines
            )
        }
    }
}

@Composable
private fun OverlayToggle(label: String, checked: Boolean, onChange: (Boolean) -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(8.dp))
            .background(Color(0xFF111827).copy(alpha = 0.72f))
            .padding(horizontal = 10.dp, vertical = 3.dp),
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


@Composable
internal fun DuoSettings(state: OverlayState, onSetting: (String,String) -> Unit) {
    if(state.duoSystem in com.bitprism16.scanner.DuoCartridge.sega) {
        val desc=when(state.duoSystem) {
            "MD" -> "Mega Drive / Genesis\nWide расширяет H40 и H32 до 400 пикселей. Y/B/A → A/B/C, L/X/R → X/Y/Z."
            "GG" -> "Game Gear\nWide открывает боковые области до 256 × 144. B/A → 1/2."
            else -> "Master System\nИсходный кадр. B/A → 1/2. Start → пауза."
        }
        Text(desc,color=PrismCyan,fontSize=13.sp)
        state.duoPrimaryFrame?.let { Text(it.width.toString()+" × "+it.height,color=PrismAmber,fontSize=13.sp) }
        if(state.duoSystem!="SMS") Text("Авто сохраняет оригинал. Если в Wide по краям виден мусор, верните исходный режим. Выбор запоминается для игры.",color=Color(0xFFB7C7DA),fontSize=12.sp)
        return
    }
    SectionLabel("PPU · " + when (state.duoPlanes) {
        6 -> "6 слоёв"
        1 -> "Исходный кадр"
        else -> "Ожидание кадра"
    })
    SegmentedRow(listOf("0" to "Базовый","1" to "По слоям"),
        if (state.duoTap) "1" else "0", PrismCyan,{ onSetting("tap",it) })
    if (state.graphicsStyle=="classic") Text("Classic всегда использует исходный кадр.",color=Color(0xFFB7C7DA),fontSize=11.sp)
    if (state.duoTap && state.graphicsStyle != "classic") {
        SectionLabel("ОТРАЖЕНИЯ · СЛОЙ ВОДЫ")
        val options = if(state.duoSystem=="GBA") listOf("-1" to "Выкл","0" to "BG0","1" to "BG1","2" to "BG2","3" to "BG3")
            else listOf("-1" to "Выкл","0" to "BG")
        SegmentedRow(options,state.duoWater.toString(),PrismCyan,{ onSetting("water",it) })
        Text("Эффект применяется ко всему выбранному фону.",color=Color(0xFFB7C7DA),fontSize=11.sp)
    }
    if (state.duoSystem=="GB" || state.duoSystem=="GBC") {
        SectionLabel("ПАЛИТРА МОНОХРОМНЫХ ИГР")
        SegmentedRow(listOf("gbc" to "Авто","dmg" to "DMG","pocket" to "Pocket","sgb" to "SGB"),
            state.duoPalette,PrismAmber,{ onSetting("palette",it) })
        Text("При следующем открытии игры. Цветные игры сохраняют свои цвета.",color=Color(0xFFB7C7DA),fontSize=11.sp)
    }
}
