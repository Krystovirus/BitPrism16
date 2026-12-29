using System;
using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>What the A button would do now (<see cref="Player.WhatAWouldDo"/>).</summary>
public enum AWouldDo { Nothing, Lift, Throw, Grab, Read, Open, Ask, Buy, Dash, Swim }

public static partial class Player
{
    private static readonly byte[] s_ramBeforeA = new byte[g_ram.Length];

    /// <summary>
    /// Port: what the A button would do now where Link stands, for what shows it (Game.Link.ActionOfA), and the sprite it would
    /// do it to (-1: none). It looks as the game does when A is pressed, then puts the memory back as it was: the game is not changed.
    /// </summary>
    public static (AWouldDo What, int Sprite) WhatAWouldDo()
    {
        if (submodule_index != 0 || main_module_index is not (7 or 9 or 11) || flag_is_link_immobilized != 0 || link_incapacitated_timer != 0)
            return (AWouldDo.Nothing, -1);
        if ((link_state_bits & 0x80) != 0)
            return (AWouldDo.Throw, -1);
        int state = link_player_handler_state;
        if (state == kPlayerState_Swimming)
            return (AWouldDo.Swim, -1);
        if (Sprite.AskedForA >= 0)
            return (AWouldDo.Ask, Sprite.AskedForA);
        if (Sprite.WareTouched >= 0)
            return (AWouldDo.Buy, Sprite.WareTouched);
        bool bunny = state is kPlayerState_PermaBunny or kPlayerState_TempBunny;
        if (state != kPlayerState_Ground && !(bunny && GameFaults.Corrected(GameFaults.BunnyCannotRead)))
            return (AWouldDo.Nothing, -1);
        if (!bunny)
        {
            if (link_item_in_hand != 0 || (link_position_mode & 0x1f) != 0 || byte_7E0379 != 0 || button_b_frames < 9 && (button_mask_b_y & 0x80) != 0)
                return (AWouldDo.Nothing, -1);
            if ((link_state_bits | link_grabbing_wall) != 0 || link_need_for_pullforrupees_sprite != 0 && link_direction_facing == 0 || link_is_near_moveable_statue != 0)
                return (AWouldDo.Grab, -1);
            if ((flag_is_ancilla_to_pick_up | flag_is_sprite_to_pick_up) != 0)
                return (AWouldDo.Lift, -1);
        }
        Buffer.BlockCopy(g_ram, 0, s_ramBeforeA, 0, g_ram.Length);
        try
        {
            byte action = Link_HandleLiftables();
            bool dashes = GameHost.Items.DashWithoutBoots && (player_near_pit_state == 0 || tiledetect_pit_tile == 0);
            if (bunny ? action != 4 : (kAbilityBitmasks[action] & (link_ability_flags | (dashes ? 4 : 0))) == 0)
                return (AWouldDo.Nothing, -1);
            return (action switch
            {
                1 => AWouldDo.Lift,
                2 when player_on_somaria_platform == 0 => AWouldDo.Dash,
                3 when (button_mask_b_y & 0x80) == 0 || button_b_frames < 9 => AWouldDo.Grab,
                4 => AWouldDo.Read,
                5 when link_direction_facing == 0 && link_auxiliary_state == 0 && (item_receipt_method == 0 || ItemReceipts.LeftOn()) => AWouldDo.Open,
                _ => AWouldDo.Nothing,
            }, -1);
        }
        finally
        {
            Buffer.BlockCopy(s_ramBeforeA, 0, g_ram, 0, g_ram.Length);
        }
    }
}
