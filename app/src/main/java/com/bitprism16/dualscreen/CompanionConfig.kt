package com.bitprism16.dualscreen

import android.content.Context
import com.bitprism16.bridge.NativeEngine
import org.json.JSONObject

data class MemoryBinding(
    val name: String,
    val domain: Int,
    val address: Int,
    val type: String, // u8, u16_le
    val scale: Float = 1f
)

data class SafeWriteGuard(
    val binding: String,
    val allowedValues: Set<Int>
)

data class QuickEquipSlot(
    val id: String,
    val label: String,
    val ownedBinding: String,
    val writeValue: Int
)

data class TelemetryBadgeSpec(
    val key: String,
    val label: String,
    val icon: String,
    val offset: Int = 0
)

data class CompanionConfig(
    val gameId: String,
    val title: String,
    val layoutMode: String, // "zelda_map" | "nes_deck"
    val pollRateHz: Int,
    val safeWriteGuard: SafeWriteGuard?,
    val bindings: Map<String, MemoryBinding>,
    val telemetryBadges: List<TelemetryBadgeSpec>,
    val quickEquipSlots: List<QuickEquipSlot>
) {
    companion object {
        fun fromAsset(context: Context, assetPath: String): CompanionConfig {
            val text = context.assets.open(assetPath).bufferedReader().use { it.readText() }
            val root = JSONObject(text)
            val gameId = root.getString("game_id")
            val defaultLayout = if (gameId.contains("zelda") || gameId.contains("sandbox")) "zelda_map" else "nes_deck"
            val layoutMode = root.optString("layout_mode", defaultLayout).ifBlank { defaultLayout }

            val guardObj = root.optJSONObject("safe_write_guard")
            val guard = guardObj?.let { g ->
                val arr = g.getJSONArray("allowed_values")
                val vals = buildSet { for (i in 0 until arr.length()) add(arr.getInt(i)) }
                SafeWriteGuard(g.getString("binding"), vals)
            }

            val bindObj = root.optJSONObject("memory_bindings")
            val map = linkedMapOf<String, MemoryBinding>()
            if (bindObj != null) {
                val keys = bindObj.keys()
                while (keys.hasNext()) {
                    val k = keys.next()
                    val b = bindObj.getJSONObject(k)
                    val dom = when (b.optString("domain", "WRAM").uppercase()) {
                        "SRAM" -> NativeEngine.DOMAIN_SRAM
                        "VRAM" -> NativeEngine.DOMAIN_VRAM
                        "OAM"  -> NativeEngine.DOMAIN_OAM
                        "CGRAM" -> NativeEngine.DOMAIN_CGRAM
                        else   -> NativeEngine.DOMAIN_WRAM
                    }
                    val addrStr = b.getString("addr").removePrefix("0x").removePrefix("0X")
                    map[k] = MemoryBinding(
                        name = k,
                        domain = dom,
                        address = addrStr.toInt(16),
                        type = b.optString("type", "u8"),
                        scale = b.optDouble("scale", 1.0).toFloat()
                    )
                }
            }

            val badges = mutableListOf<TelemetryBadgeSpec>()
            val badgeArr = root.optJSONArray("telemetry_badges")
            if (badgeArr != null) {
                for (i in 0 until badgeArr.length()) {
                    val b = badgeArr.getJSONObject(i)
                    badges += TelemetryBadgeSpec(
                        key = b.getString("key"),
                        label = b.getString("label"),
                        icon = b.optString("icon", "•"),
                        offset = b.optInt("offset", 0)
                    )
                }
            }

            val slots = mutableListOf<QuickEquipSlot>()
            val slotArr = root.optJSONArray("quick_equip_slots")
            if (slotArr != null) {
                for (i in 0 until slotArr.length()) {
                    val s = slotArr.getJSONObject(i)
                    slots += QuickEquipSlot(
                        id = s.getString("id"),
                        label = s.getString("label"),
                        ownedBinding = s.getString("owned_binding"),
                        writeValue = s.getInt("write_value")
                    )
                }
            }

            return CompanionConfig(
                gameId = gameId,
                title = root.optString("title", "BitPrism Companion"),
                layoutMode = layoutMode,
                pollRateHz = root.optInt("poll_rate_hz", 20).coerceIn(5, 60),
                safeWriteGuard = guard,
                bindings = map,
                telemetryBadges = badges,
                quickEquipSlots = slots
            )
        }
    }
}
