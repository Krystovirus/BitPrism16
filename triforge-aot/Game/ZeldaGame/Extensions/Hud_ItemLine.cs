using System;
using System.Collections.Generic;
using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port, not in zelda3 (the option "Hold L or R to choose", with "Items on L and R"): L or R kept down shows Link's items in a
/// line, the one on Y in its middle. Left and right choose it, with Y held they sort the line. One step more of the
/// interface's module: the game stands still as in its item menu. The program draws the line over the picture.
/// </summary>
public static partial class Hud
{
    internal const int kItemLine = 12;   // its step (submodule_index)
    private const int kLineOpens = 12, kLineRepeats = 16, kLineStep = 6;   // frames

    private static int s_lineHeld;   // how long L or R has been down; in the line, how long left or right has

    private const uint kLineFeatures = Features.kFeatures0_ItemLine | Features.kFeatures0_SwitchLR;
    private static bool ItemLineOn => (Features.enhanced_features0 & kLineFeatures) == kLineFeatures;

    /// <summary>The line shows.</summary>
    internal static bool ItemLineOpen => main_module_index == 14 && submodule_index == kItemLine;

    // The buttons that change the item: those with none of their own.
    private static int LineButtons => (hud_cur_item_l == 0 ? kJoypadL_L : 0) | (hud_cur_item_r == 0 ? kJoypadL_R : 0);

    /// <summary>What L and R go through, once each, from the item on Y on (HUD items); empty with none.</summary>
    internal static List<int> LineItems()
    {
        var items = new List<int>();
        byte onY = ItemOnY, item = onY, bottle = link_item_bottle_index;
        if (item == 0 || item > kHudItemCount || !Hud_DoWeHaveThisItem(item))
            return items;
        items.Add(item);
        for (int i = 1; i < kHudItemCount; i++)
        {
            Hud_GotoNextItem_Direct(ref item, 1);
            if (item != onY && Hud_DoWeHaveThisItem(item) && InTurnOfLR(item))
                items.Add(item);
        }
        link_item_bottle_index = bottle;   // (Parallel Worlds: a bottle looked at is not yet the one in use)
        return items;
    }

    // (the option "L and R: first four only")
    private static bool InTurnOfLR(byte item) => (Features.enhanced_features0 & Features.kFeatures0_SwitchLRLimit) == 0 || Hud_GetItemPosition(item) <= 3;

    // Hud_HandleItemSwitchInputs, a frame of play: the button is still down.
    private static void ItemLine_Hold()
    {
        if (!ItemLineOn || (joypad1L_last & LineButtons) == 0 || (filtered_joypad_L & LineButtons) != 0)
        {
            s_lineHeld = 0;
            return;
        }
        if (++s_lineHeld < kLineOpens || LineItems().Count < 2)
            return;
        s_lineHeld = 0;
        saved_module_for_menu = main_module_index;
        (main_module_index, submodule_index) = (14, kItemLine);
    }

    // Module0E_Interface, each frame the line shows.
    internal static void Hud_ItemLine()
    {
        if (!ItemLineOn || (joypad1L_last & LineButtons) == 0)
        {
            s_lineHeld = 0;
            (main_module_index, submodule_index) = (saved_module_for_menu, 0);
            return;
        }
        int sides = joypad1H_last & (kJoypadH_Left | kJoypadH_Right);
        s_lineHeld = sides == 0 || (filtered_joypad_H & sides) != 0 ? 0 : s_lineHeld + 1;
        bool again = s_lineHeld >= kLineRepeats && (s_lineHeld - kLineRepeats) % kLineStep == 0;
        int way = again ? sides : filtered_joypad_H & sides;
        way = way == kJoypadH_Left || way == 0 && (filtered_joypad_L & kJoypadL_L) != 0 ? -1
            : way == kJoypadH_Right || way == 0 && (filtered_joypad_L & kJoypadL_R) != 0 ? 1 : 0;
        if (way == 0 || LineItems() is not { Count: >= 2 } items)
            return;
        byte other = (byte)items[way > 0 ? 1 : ^1];
        if ((joypad1H_last & kJoypadH_Y) != 0)
        {
            // (as Hud_ReorderItem, with the item beside it in the line: those Link does not have are not there)
            if (get_hud_inventory_order(0) == 0)
                for (int i = 0; i < 24; i++)
                    set_hud_inventory_order(i, (byte)(i + 1));
            int at = Hud_GetItemPosition(items[0]), to = Hud_GetItemPosition(other);
            set_hud_inventory_order(at, other);
            set_hud_inventory_order(to, (byte)items[0]);
        }
        else
        {
            PutOnY(other);
            Hud_UpdateEquippedItem();
            Hud_UpdateItemBox();
            flag_update_hud_in_nmi++;
        }
        sound_effect_2 = 32;
    }

    /// <summary>The tiles of an item's name as the menu shows it, eight by two; Parallel Worlds' in one line (<see cref="NameRows"/>).</summary>
    internal static ushort[] NameTiles(int hudItem)
    {
        if (PwMenu)
            return PwItemName(hudItem);
        var (text, at) = Hud_ItemName(hudItem, 0);
        return text.AsSpan(at, 16).ToArray();
    }

    internal static int NameRows => PwMenu ? 1 : 2;
}
