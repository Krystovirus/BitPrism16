package com.bitprism16.ui.overlay

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.waitForUpOrCancellation
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.height
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bitprism16.bridge.NativeEngine
import com.bitprism16.ui.theme.PrismAmber
import com.bitprism16.ui.theme.PrismCyan
import com.bitprism16.ui.theme.PrismEmerald
import com.bitprism16.ui.theme.PrismIndigo
import com.bitprism16.ui.theme.PrismMagenta
import com.bitprism16.ui.theme.PrismObsidian

@Composable
fun TouchControlsOverlay(
    onTouchButtonsChanged: (Int) -> Unit
) {
    var mask by remember { mutableIntStateOf(0) }

    fun setBit(bit: Int, down: Boolean) {
        val next = if (down) (mask or bit) else (mask and bit.inv())
        if (next != mask) {
            mask = next
            onTouchButtonsChanged(next)
        }
    }

    DisposableEffect(Unit) {
        onDispose {
            onTouchButtonsChanged(0)
        }
    }

    BoxWithConstraints(
        modifier = Modifier
            .fillMaxSize()
            .padding(horizontal = 12.dp, vertical = 10.dp)
    ) {
        // Reserve the PRISM badge row and fit the shoulder and lower controls to this
        // actual display in dp, not physical pixels (Retroid and other DPI settings).
        val layout = TouchControlLayout.fit(maxWidth.value, maxHeight.value)
        val buttonSize = layout.keySize.dp
        val diamondGap = layout.diamondGap.dp
        val centerBottom = layout.centerBottom.dp
        val clusterBottom = layout.clusterBottom.dp
        // Shoulder buttons L & R
        TouchPill(
            label = "L",
            bit = NativeEngine.BTN_L,
            active = (mask and NativeEngine.BTN_L) != 0,
            accent = PrismCyan,
            onPress = ::setBit,
            modifier = Modifier
                .align(Alignment.TopStart)
                .padding(top = 36.dp)
                .width(layout.shoulderWidth.dp)
                .height(48.dp)
        )
        TouchPill(
            label = "R",
            bit = NativeEngine.BTN_R,
            active = (mask and NativeEngine.BTN_R) != 0,
            accent = PrismCyan,
            onPress = ::setBit,
            modifier = Modifier
                .align(Alignment.TopEnd)
                .padding(top = 36.dp)
                .width(layout.shoulderWidth.dp)
                .height(48.dp)
        )

        // Bottom-left: Glass D-Pad
        Column(
            modifier = Modifier.align(Alignment.BottomStart).padding(bottom = clusterBottom),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            TouchKey(
                label = "▲",
                bit = NativeEngine.BTN_UP,
                active = (mask and NativeEngine.BTN_UP) != 0,
                accent = PrismCyan,
                size = buttonSize,
                onPress = ::setBit
            )
            Row(horizontalArrangement = Arrangement.spacedBy(diamondGap)) {
                TouchKey(
                    label = "◀",
                    bit = NativeEngine.BTN_LEFT,
                    active = (mask and NativeEngine.BTN_LEFT) != 0,
                    accent = PrismCyan,
                    size = buttonSize,
                    onPress = ::setBit
                )
                TouchKey(
                    label = "▶",
                    bit = NativeEngine.BTN_RIGHT,
                    active = (mask and NativeEngine.BTN_RIGHT) != 0,
                    accent = PrismCyan,
                    size = buttonSize,
                    onPress = ::setBit
                )
            }
            TouchKey(
                label = "▼",
                bit = NativeEngine.BTN_DOWN,
                active = (mask and NativeEngine.BTN_DOWN) != 0,
                accent = PrismCyan,
                size = buttonSize,
                onPress = ::setBit
            )
        }

        // Bottom-center: SELECT / START
        Row(
            modifier = Modifier
                .align(Alignment.BottomCenter)
                .padding(bottom = centerBottom),
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            TouchPill(
                label = "SELECT",
                bit = NativeEngine.BTN_SELECT,
                active = (mask and NativeEngine.BTN_SELECT) != 0,
                accent = Color(0xFF94A3B8),
                modifier = Modifier.width(72.dp).height(48.dp),
                onPress = ::setBit
            )
            TouchPill(
                label = "START",
                bit = NativeEngine.BTN_START,
                active = (mask and NativeEngine.BTN_START) != 0,
                accent = PrismCyan,
                modifier = Modifier.width(72.dp).height(48.dp),
                onPress = ::setBit
            )
        }

        // Bottom-right: SNES A/B/X/Y Diamond
        Column(
            modifier = Modifier.align(Alignment.BottomEnd).padding(bottom = clusterBottom),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            TouchKey(
                label = "X",
                bit = NativeEngine.BTN_X,
                active = (mask and NativeEngine.BTN_X) != 0,
                accent = PrismIndigo,
                size = buttonSize,
                onPress = ::setBit
            )
            Row(horizontalArrangement = Arrangement.spacedBy(diamondGap)) {
                TouchKey(
                    label = "Y",
                    bit = NativeEngine.BTN_Y,
                    active = (mask and NativeEngine.BTN_Y) != 0,
                    accent = PrismEmerald,
                    size = buttonSize,
                    onPress = ::setBit
                )
                TouchKey(
                    label = "A",
                    bit = NativeEngine.BTN_A,
                    active = (mask and NativeEngine.BTN_A) != 0,
                    accent = PrismMagenta,
                    size = buttonSize,
                    onPress = ::setBit
                )
            }
            TouchKey(
                label = "B",
                bit = NativeEngine.BTN_B,
                active = (mask and NativeEngine.BTN_B) != 0,
                accent = PrismAmber,
                size = buttonSize,
                onPress = ::setBit
            )
        }
    }
}

@Composable
private fun TouchKey(
    label: String,
    bit: Int,
    active: Boolean,
    accent: Color,
    size: Dp,
    onPress: (Int, Boolean) -> Unit
) {
    val press by rememberUpdatedState(onPress)
    Box(
        contentAlignment = Alignment.Center,
        modifier = Modifier
            .size(size)
            .clip(CircleShape)
            .background(if (active) accent.copy(alpha = 0.42f) else PrismObsidian.copy(alpha = 0.44f))
            .border(1.5.dp, if (active) accent else accent.copy(alpha = 0.52f), CircleShape)
            .semantics { contentDescription = label }
            .pointerInput(bit) {
                awaitEachGesture {
                    awaitFirstDown(requireUnconsumed = false)
                    press(bit, true)
                    try {
                        waitForUpOrCancellation()
                    } finally {
                        press(bit, false)
                    }
                }
            }
    ) {
        Text(
            text = label,
            color = if (active) Color.White else Color.White.copy(alpha = 0.85f),
            fontSize = 15.sp,
            fontWeight = FontWeight.Black
        )
    }
}

@Composable
private fun TouchPill(
    label: String,
    bit: Int,
    active: Boolean,
    accent: Color,
    onPress: (Int, Boolean) -> Unit,
    modifier: Modifier = Modifier
) {
    val press by rememberUpdatedState(onPress)
    Box(
        contentAlignment = Alignment.Center,
        modifier = modifier
            .clip(RoundedCornerShape(999.dp))
            .background(if (active) accent.copy(alpha = 0.42f) else PrismObsidian.copy(alpha = 0.48f))
            .border(1.dp, if (active) accent else accent.copy(alpha = 0.5f), RoundedCornerShape(999.dp))
            .semantics { contentDescription = label }
            .pointerInput(bit) {
                awaitEachGesture {
                    awaitFirstDown(requireUnconsumed = false)
                    press(bit, true)
                    try {
                        waitForUpOrCancellation()
                    } finally {
                        press(bit, false)
                    }
                }
            }
            .padding(horizontal = 8.dp, vertical = 4.dp)
    ) {
        Text(
            text = label,
            color = Color.White,
            fontSize = 10.sp,
            fontWeight = FontWeight.ExtraBold,
            letterSpacing = 1.sp
        )
    }
}
