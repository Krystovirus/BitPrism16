package com.bitprism16.ui.library

import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.rememberScrollState
import androidx.compose.runtime.saveable.rememberSaveable
import com.bitprism16.scanner.DuoCartridge
import com.bitprism16.scanner.DuoWideCompatibility
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.GridItemSpan
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bitprism16.R
import com.bitprism16.scanner.MatchTier
import com.bitprism16.scanner.ScannedRom
import com.bitprism16.ui.theme.PrismAmber
import com.bitprism16.ui.theme.PrismCard
import com.bitprism16.ui.theme.PrismCyan
import com.bitprism16.ui.theme.PrismEmerald
import com.bitprism16.ui.theme.PrismIndigo
import com.bitprism16.ui.theme.PrismMagenta
import com.bitprism16.ui.theme.PrismObsidian
import com.bitprism16.ui.theme.PrismSpectralBrush

@Composable
fun LibraryScreen(
    roms: List<ScannedRom>,
    driverLabel: String,
    onSelectRomFolder: (String) -> Unit,
    onImportTurnipDriver: () -> Unit,
    onMdPlayer: () -> Unit,
    onMdChoose: (ScannedRom) -> Unit,
    onLaunchRom: (ScannedRom, Boolean) -> Unit,
    firmwareRequest: String? = null,
    onFirmwareRequestHandled: () -> Unit = {}
) {
    var showLicenses by rememberSaveable { mutableStateOf(false) }
    if (showLicenses) LicensesDialog { showLicenses = false }
    var activeFilter by rememberSaveable { mutableStateOf("ALL") }
    val useEmulatorOverride = remember { mutableStateMapOf<String, Boolean>() }

    val filtered = remember(roms, activeFilter) {
        roms.filter { r ->
            when (activeFilter) {
                "SNES", "NES", "GB", "GBC", "GBA", "MD", "SMS", "GG" -> r.identification.system == activeFilter
                "NATIVE" -> r.isBuiltInDemo || r.identification.matchedGame?.preferredRuntime?.startsWith("native") == true
                else     -> true
            }
        }
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(PrismObsidian)
    ) {
        // Obsidian triangular wireframe + glowing glass prism backdrop
        Canvas(modifier = Modifier.fillMaxSize()) {
            val step = 76.dp.toPx()
            val gridCol = Color(0xFF94A3B8).copy(alpha = 0.06f)
            var y = 0f
            while (y < size.height + step) {
                drawLine(gridCol, Offset(0f, y), Offset(size.width, y), strokeWidth = 1f)
                y += step * 0.86f
            }
            val cx = size.width * 0.5f
            val cy = size.height * 0.54f
            val r = minOf(size.width, size.height) * 0.30f

            // Incoming pixel ray & rainbow refraction beams
            drawLine(
                brush = Brush.horizontalGradient(listOf(Color.Transparent, Color.White.copy(alpha = 0.32f))),
                start = Offset(0f, cy - r * 0.12f),
                end = Offset(cx - r * 0.35f, cy),
                strokeWidth = 14f
            )
            listOf(PrismAmber, PrismEmerald, PrismCyan, PrismIndigo, PrismMagenta).forEachIndexed { idx, col ->
                val dy = (idx - 2) * 26f
                drawLine(
                    brush = Brush.horizontalGradient(listOf(col.copy(alpha = 0.34f), Color.Transparent)),
                    start = Offset(cx + r * 0.32f, cy),
                    end = Offset(size.width, cy + dy * 1.9f),
                    strokeWidth = 18f
                )
            }

            // Glass prism outline
            val prism = Path().apply {
                moveTo(cx, cy - r)
                lineTo(cx + r * 0.92f, cy + r * 0.72f)
                lineTo(cx - r * 0.92f, cy + r * 0.72f)
                close()
            }
            drawPath(prism, color = Color(0xFF0F172A).copy(alpha = 0.55f))
            drawPath(prism, brush = PrismSpectralBrush, style = Stroke(width = 3f))
        }

        Column(modifier = Modifier.fillMaxSize()) {
            // Top bar
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(PrismObsidian.copy(alpha = 0.82f))
                    .padding(horizontal = 20.dp, vertical = 12.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Row(
                    modifier = Modifier.weight(1f),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    Image(
                        painter = painterResource(id = R.drawable.bitprism_icon_badge),
                        contentDescription = "BitPrism16",
                        contentScale = ContentScale.Crop,
                        modifier = Modifier
                            .size(40.dp)
                            .clip(RoundedCornerShape(10.dp))
                            .border(1.dp, PrismCyan.copy(alpha = 0.45f), RoundedCornerShape(10.dp))
                    )
                    Column(verticalArrangement = Arrangement.spacedBy(1.dp)) {
                        Image(
                            painter = painterResource(id = R.drawable.bitprism_wordmark),
                            contentDescription = "BITPRISM RETRO TO ULTRA",
                            contentScale = ContentScale.Fit,
                            modifier = Modifier.height(30.dp)
                        )
                        Text(
                            text = "STAGE 4 • Nintendo / Sega",
                            color = Color(0xFF94A3B8),
                            fontSize = 8.sp,
                            letterSpacing = 1.6.sp
                        )
                    }
                }

                Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                    Text(
                        text = driverLabel,
                        color = PrismCyan,
                        fontSize = 10.sp,
                        fontWeight = FontWeight.SemiBold,
                        modifier = Modifier
                            .clip(RoundedCornerShape(8.dp))
                            .background(Color(0xFF0F172A))
                            .border(1.dp, PrismCyan.copy(alpha = 0.45f), RoundedCornerShape(8.dp))
                            .clickable { onImportTurnipDriver() }
                            .padding(horizontal = 10.dp, vertical = 5.dp)
                    )
                    Text(
                        text = if (activeFilter in DuoCartridge.systems || activeFilter in listOf("SNES", "NES")) "+ Папка $activeFilter" else "+ Папка ROM",
                        color = Color.White,
                        fontSize = 11.sp,
                        fontWeight = FontWeight.Bold,
                        modifier = Modifier
                            .clip(RoundedCornerShape(8.dp))
                            .background(Brush.horizontalGradient(listOf(PrismCyan.copy(alpha = 0.35f), PrismIndigo.copy(alpha = 0.35f))))
                            .border(1.dp, PrismCyan, RoundedCornerShape(8.dp))
                            .clickable { onSelectRomFolder(activeFilter) }
                            .padding(horizontal = 12.dp, vertical = 5.dp)
                    )
                }
            }

                Row(modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()).padding(horizontal = 12.dp, vertical = 4.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    FirmwareImportButton(firmwareRequest, onFirmwareRequestHandled)
                    if (activeFilter == "MD") {
                        Text("MD Companion · CD", color = PrismAmber, fontSize = 12.sp,
                            modifier = Modifier.clickable { onMdPlayer() }.padding(9.dp))
                    }
                    (listOf("ALL", "SNES", "NES") + DuoCartridge.systems + "NATIVE").forEach { tab ->
                        val active = (activeFilter == tab)
                        Text(
                            text = tab,
                            color = if (active) Color.White else Color(0xFF94A3B8),
                            fontSize = 11.sp,
                            fontWeight = FontWeight.Bold,
                            modifier = Modifier
                                .clip(RoundedCornerShape(999.dp))
                                .background(if (active) PrismCyan.copy(alpha = 0.24f) else Color(0xFF111827))
                                .border(1.dp, if (active) PrismCyan else Color(0xFF334155), RoundedCornerShape(999.dp))
                                .clickable { activeFilter = tab }
                                .padding(horizontal = 12.dp, vertical = 5.dp)
                        )
                    }
                    Text(
                        text = "Лицензии",
                        color = PrismCyan,
                        fontSize = 11.sp,
                        modifier = Modifier.clickable { showLicenses = true }
                            .padding(horizontal = 12.dp, vertical = 5.dp)
                    )
                }

            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(1.dp)
                    .background(PrismSpectralBrush)
            )

            // ROM Card Grid
            LazyVerticalGrid(
                columns = GridCells.Adaptive(minSize = 230.dp),
                contentPadding = PaddingValues(18.dp),
                horizontalArrangement = Arrangement.spacedBy(14.dp),
                verticalArrangement = Arrangement.spacedBy(14.dp),
                modifier = Modifier.weight(1f)
            ) {
                item(span = { GridItemSpan(maxLineSpan) }) {
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(190.dp)
                            .clip(RoundedCornerShape(16.dp))
                            .background(Color(0xFF05070E))
                            .border(1.dp, PrismSpectralBrush, RoundedCornerShape(16.dp)),
                        contentAlignment = Alignment.Center
                    ) {
                        Image(
                            painter = painterResource(id = R.drawable.bitprism_hero_banner),
                            contentDescription = "BITPRISM — RETRO TO ULTRA",
                            contentScale = ContentScale.Fit,
                            modifier = Modifier.fillMaxSize()
                        )
                        Box(
                            modifier = Modifier
                                .fillMaxSize()
                                .background(
                                    Brush.horizontalGradient(
                                        0.0f to Color(0xFF05070E).copy(alpha = 0.72f),
                                        0.16f to Color.Transparent,
                                        0.84f to Color.Transparent,
                                        1.0f to Color(0xFF05070E).copy(alpha = 0.72f)
                                    )
                                )
                        )
                    }
                }

                items(filtered) { rom ->
                    val key = rom.uri?.toString() ?: rom.fileName
                    val forceEmu = useEmulatorOverride[key] == true
                    RomLibraryCard(
                        rom = rom,
                        forceEmulator = forceEmu,
                        onToggleCore = {
                            if (rom.identification.system == "MD") onMdChoose(rom)
                            else useEmulatorOverride[key] = !forceEmu
                        },
                        onClick = { onLaunchRom(rom, forceEmu) }
                    )
                }
            }
        }
    }
}

@Composable
private fun RomLibraryCard(
    rom: ScannedRom,
    forceEmulator: Boolean,
    onToggleCore: () -> Unit,
    onClick: () -> Unit
) {
    val id = rom.identification
    val gameId = id.matchedGame?.id
    val title = id.matchedGame?.title ?: rom.fileName
    val supportsNativeTriforge = gameId == "snes_zelda_alttp" || gameId == "nes_zelda_1" || gameId == "nes_zelda_2"
    val canSwitchCore = supportsNativeTriforge
    val runningNative = rom.isBuiltInDemo || (supportsNativeTriforge && !forceEmulator)
    val mapperInfo = when {
        id.nesMapper == -1 -> "FDS Disk System"
        id.nesMapper != null -> "Mapper #${id.nesMapper}"
        else -> "NES / Dendy"
    }
    val borderBrush = if (rom.isBuiltInDemo || runningNative) PrismSpectralBrush else Brush.linearGradient(
        listOf(Color(0xFF334155), Color(0xFF1E293B))
    )

    Column(
        modifier = Modifier
            .clip(RoundedCornerShape(14.dp))
            .background(PrismCard)
            .border(if (rom.isBuiltInDemo || runningNative) 1.5.dp else 1.dp, borderBrush, RoundedCornerShape(14.dp))
            .clickable { onClick() }
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            PrismBadge(
                text = if (rom.isBuiltInDemo) "SANDBOX ABI v2" else id.system,
                color = if (rom.isBuiltInDemo) PrismCyan else PrismIndigo
            )
            if (id.isModOrTranslation) {
                PrismBadge(text = "RU / MOD", color = PrismEmerald)
            }
        }

        Text(
            text = title,
            color = Color.White,
            fontSize = 14.sp,
            fontWeight = FontWeight.ExtraBold,
            maxLines = 2,
            overflow = TextOverflow.Ellipsis
        )

        Text(
            text = when {
                rom.isBuiltInDemo -> "16:9 Vulkan PBR • Water SSR • Radiance GI • WRAM"
                gameId == "snes_zelda_alttp" -> if (forceEmulator) "bsnes-hd Z-Tap • Единый .srm с Triforge NativeAOT" else "Triforge NativeAOT • Единый .srm с bsnes-hd"
                supportsNativeTriforge -> if (forceEmulator) "FCEUmm Prism Z-Tap • Smart 16:9 • Save States • $mapperInfo" else "Triforge NativeAOT • Widescreen 384×240 • Локализация RU"
                id.system == "SNES" -> "bsnes-hd Prism PPU Z-Tap • 16:9 Widescreen • WRAM"
                id.system == "NES" -> "FCEUmm Prism Z-Tap • Smart 16:9 • $mapperInfo"
                id.system == "MD" -> "GX Wide · MD Companion 0.72"
                id.system in DuoCartridge.sega -> "Genesis Plus GX Wide • " + when(id.system) {
                    "MD" -> "Mega Drive / Genesis"
                    "SMS" -> "Master System"
                    else -> "Game Gear"
                }
                id.system in DuoCartridge.systems -> "gba-duo • mGBA • второй экран для поддерживаемых игр"
                else -> rom.fileName
            },
            color = Color(0xFF94A3B8),
            fontSize = 11.sp,
            maxLines = 2,
            overflow = TextOverflow.Ellipsis
        )

        if (id.system in DuoCartridge.systems && id.system !in DuoCartridge.sega) {
            val wide = rom.duoWide
            Text(
                text = wide?.let { "Wide • таблица: ${it.recommendation.label}" } ?: "Wide • нет совпадения в таблице",
                color = if (wide?.recommendation == DuoWideCompatibility.Recommendation.ENABLE) PrismEmerald else Color(0xFF94A3B8),
                fontSize = 10.sp,
                fontWeight = FontWeight.SemiBold
            )
            if (wide != null) {
                Text(
                    text = "${wide.edges} (по названию, не CRC)",
                    color = Color(0xFF94A3B8),
                    fontSize = 10.sp,
                    maxLines = 3,
                    overflow = TextOverflow.Ellipsis
                )
            }
        }

        Spacer(modifier = Modifier.height(2.dp))

        Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
            if (id.system == "MD") {
                Text("Выбрать ядро ⇄", color = PrismCyan, fontWeight = FontWeight.Bold,
                    fontSize = 12.sp, modifier = Modifier.clickable { onToggleCore() }.padding(7.dp))
            } else if (canSwitchCore) {
                val altLabel = if (id.system == "SNES") "🎛 BSNES-HD ⇄" else "🎛 FCEUMM PRISM ⇄"
                Text(
                    text = if (forceEmulator) altLabel else "⚡ NATIVE AOT ⇄",
                    color = if (forceEmulator) PrismAmber else PrismCyan,
                    fontSize = 9.sp,
                    fontWeight = FontWeight.ExtraBold,
                    modifier = Modifier
                        .clip(RoundedCornerShape(5.dp))
                        .background((if (forceEmulator) PrismAmber else PrismCyan).copy(alpha = 0.22f))
                        .border(1.dp, if (forceEmulator) PrismAmber else PrismCyan, RoundedCornerShape(5.dp))
                        .clickable { onToggleCore() }
                        .padding(horizontal = 7.dp, vertical = 2.dp)
                )
            } else {
                PrismBadge(
                    text = when {
                        rom.isBuiltInDemo -> "NATIVE DEMO"
                        runningNative -> "⚡ TRIFORGE AOT"
                        id.system == "SNES" -> "🎛 BSNES-HD"
                        id.system == "NES" -> "🎛 FCEUMM PRISM"
                        id.system in DuoCartridge.sega -> "SEGA"
                id.system in DuoCartridge.systems -> "GBA-DUO"
                        else -> id.matchedGame?.fallbackCore ?: "CORE"
                    },
                    color = if (runningNative) PrismCyan else PrismAmber
                )
            }
            PrismBadge(text = "VULKAN UHD", color = PrismAmber)
            if (id.matchedGame?.companionProfile != null || id.system in DuoCartridge.systems || id.system == "NES" || rom.isBuiltInDemo) {
                PrismBadge(text = "2-SCREEN", color = PrismMagenta)
            }
        }
    }
}

@Composable
private fun PrismBadge(text: String, color: Color) {
    Text(
        text = text,
        color = color,
        fontSize = 9.sp,
        fontWeight = FontWeight.ExtraBold,
        modifier = Modifier
            .clip(RoundedCornerShape(5.dp))
            .background(color.copy(alpha = 0.16f))
            .border(1.dp, color.copy(alpha = 0.45f), RoundedCornerShape(5.dp))
            .padding(horizontal = 6.dp, vertical = 2.dp)
    )
}
