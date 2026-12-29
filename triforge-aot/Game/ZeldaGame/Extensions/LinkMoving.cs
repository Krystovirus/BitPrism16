using System;
using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port (modding, ModContext.AddMove): Link carried by a mod's move. The mod says how fast and how high; the game's own steps
/// against walls, slopes, doors, pits and water take it from there. What he goes over is hidden from them while they run, by the
/// one place they all read the tiles from (<see cref="TileDetect.TileDetection_Execute"/>).
/// The game's memory stays that of a Link on the ground: a state saved in the middle of a move is a good one without the mod.
/// </summary>
public static class LinkMoving
{
    /// <summary>What a tile is to a moving Link.</summary>
    public enum Kind { Floor, Slope, Wall, Ledge, Door, Hazard, Water, Pit }

    /// <summary>What link_disable_sprite_damage holds while a move keeps him from harm (any value but 0 does): his alone to clear.</summary>
    public const byte kUntouched = 0x4d;

    private const byte kFloor = 0x00, kWall = 0x01;
    private const double kRun = 4;   // his run with the boots, pixels a frame: the fastest the game itself moves him against walls

    private static bool s_floors, s_ledges, s_walls;

    /// <summary>The game's steps are reading tiles for a move that goes over some.</summary>
    internal static bool Filters { get; private set; }

    /// <summary>What a tile's behavior is, indoors or out.</summary>
    public static Kind KindOf(byte tile, bool indoors) => tile switch
    {
        0x01 or 0x02 or 0x03 or 0x26 or 0x27 or 0x43 or 0x46 or (>= 0x50 and <= 0x5d) or 0x63 or 0x67 or (>= 0x70 and <= 0x7f) => Kind.Wall,
        0x04 or (>= 0x6c and <= 0x6f) => indoors ? Kind.Wall : Kind.Floor,
        0x0b => indoors ? Kind.Wall : Kind.Water,
        0x08 => Kind.Water,
        0x20 or (>= 0xb0 and <= 0xbd) => Kind.Pit,
        0x0d or 0x44 => Kind.Hazard,
        (>= 0x10 and <= 0x13) or (>= 0x18 and <= 0x1b) => Kind.Slope,
        >= 0x28 and <= 0x2f => Kind.Ledge,
        // (stairs between floors and doors: he takes them on foot)
        (>= 0x1d and <= 0x1f) or (>= 0x30 and <= 0x39) or (>= 0x3d and <= 0x3f) or 0x5e or 0x5f => indoors ? Kind.Door : Kind.Floor,
        (>= 0x80 and <= 0xaf) or >= 0xf0 => Kind.Door,
        _ => Kind.Floor,
    };

    internal static byte Tile(byte tile, bool indoors) => s_walls ? kFloor : KindOf(tile, indoors) switch
    {
        Kind.Slope => tile,
        Kind.Wall or Kind.Door => s_floors ? kWall : tile,   // (nothing opened, pushed or read from the air)
        Kind.Ledge => s_ledges ? kFloor : s_floors ? kWall : tile,
        _ => s_floors ? kFloor : tile,
    };

    /// <summary>He could start a move now: on his feet, his hands free, not in a doorway. <paramref name="dashing"/>: or running with the boots.</summary>
    public static bool CanStart(bool dashing) =>
        (link_player_handler_state == Player.kPlayerState_Ground || dashing && IsDashing || IsOnEdge) &&
        flag_is_link_immobilized == 0 && link_prevent_from_moving == 0 && link_auxiliary_state == 0 && link_incapacitated_timer == 0 &&
        (link_state_bits | link_grabbing_wall | link_item_in_hand | link_position_mode | link_picking_throw_state) == 0 &&
        link_unk_master_sword == 0 && link_pose_for_item == 0 && link_is_transforming == 0 && link_is_bunny_mirror == 0 && link_timer_tempbunny == 0 &&
        link_is_in_deep_water == 0 && (player_near_pit_state == 0 || IsOnEdge) && player_on_somaria_platform == 0 && is_standing_in_doorway == 0 &&
        link_give_damage == 0;

    /// <summary>He runs with the boots (past their first steps on the spot).</summary>
    public static bool IsDashing => link_player_handler_state == Player.kPlayerState_StartDash && link_is_running != 0 && link_countdown_for_dash == 0;

    /// <summary>He slips at a pit's edge and does not fall yet: the last moment to jump.</summary>
    private static bool IsOnEdge => link_player_handler_state == Player.kPlayerState_FallingIntoHole && player_near_pit_state < 2;

    /// <summary>He is the move's from here on: his sword and his run put away.</summary>
    public static void Begin()
    {
        Player.Link_CancelDash();
        Player.Link_ResetSwordAndItemUsage();
        Player.Link_ResetSwimmingState();
        link_player_handler_state = Player.kPlayerState_Ground;
        link_flag_moving = link_speed_setting = link_speed_modifier = 0;
        bitmask_of_dragstate = bitfield_for_a_button = 0;
        fallhole_var1 = 0;
        fallhole_var2 = 0;
        player_near_pit_state = 0;
    }

    /// <summary>He is off the ground, hurt, or in deep water.</summary>
    public static bool IsUp => link_auxiliary_state != 0 || link_incapacitated_timer != 0 || link_is_in_deep_water != 0 || player_near_pit_state != 0;

    /// <summary>The game took him: hurt, falling, swimming, hopping down a ledge.</summary>
    public static bool IsTaken =>
        link_player_handler_state != Player.kPlayerState_Ground || link_auxiliary_state != 0 || link_incapacitated_timer != 0 || link_is_in_deep_water != 0;

    /// <summary>
    /// One frame of it: so many pixels along x and y (under 8), at this height. What stops him stops him; on the ground and over
    /// nothing, pits, water, doors and ledges take him as when he walks.
    /// </summary>
    public static void Step(double speedX, double speedY, int height, bool overFloors, bool overLedges, bool overWalls)
    {
        Player.CacheCameraPropertiesIfOutdoors();
        Player.g_ApplyLinksMovementToCamera_called = false;
        link_recoilmode_timer = 0;
        link_cant_change_direction &= 0xFE;
        link_x_page_movement_delta = link_y_page_movement_delta = 0;
        link_num_orthogonal_directions = 0;
        link_actual_vel_z = 0xff;
        link_z_coord = height > 0 ? (ushort)height : (ushort)0xffff;
        (s_floors, s_ledges, s_walls) = (overFloors, overLedges, overWalls);
        Filters = overFloors || overLedges || overWalls;
        try
        {
            // (in two goes past the speed of his run: the game puts him back at the edge of a wall he went less than a tile into)
            bool twice = Math.Abs(speedX) > kRun || Math.Abs(speedY) > kRun;
            ushort x = link_x_coord, y = link_y_coord;
            Go(twice ? speedX / 2 : speedX, twice ? speedY / 2 : speedY);
            if (twice && !IsTaken && is_standing_in_doorway == 0)
            {
                Go(speedX / 2, speedY / 2);
                // (the camera and the pages of a room: from where he was)
                (link_x_coord_safe_return_lo, link_x_coord_safe_return_hi) = ((byte)x, (byte)(x >> 8));
                (link_y_coord_safe_return_lo, link_y_coord_safe_return_hi) = ((byte)y, (byte)(y >> 8));
                (link_x_vel, link_y_vel) = ((byte)(link_x_coord - x), (byte)(link_y_coord - y));
            }
            if (!Player.g_ApplyLinksMovementToCamera_called)
                Player.HandleIndoorCameraAndDoors();
        }
        finally { Filters = false; }
        if (overFloors)
            draw_water_ripples_or_grass = 0;
    }

    private static void Go(double speedX, double speedY)
    {
        (link_actual_vel_x, link_actual_vel_y) = (Speed(speedX), Speed(speedY));
        Player.Flag67WithDirections();
        if (link_direction != 0)
            link_direction_last = link_direction;
        Player.Link_HandleDiagonalCollision();
        if ((link_direction & 3) == 0) link_actual_vel_x = 0;
        if ((link_direction & 0xc) == 0) link_actual_vel_y = 0;
        Player.Link_MovePosition();
        Player.Link_HandleCardinalCollision();
        fallhole_var1 = 0;
    }

    private static byte Speed(double pixels) => (byte)(sbyte)Math.Clamp((int)Math.Round(pixels * 16), -120, 120);

    /// <summary>What is under his feet, the worst of its four corners.</summary>
    public static Kind Under()
    {
        var worst = Kind.Floor;
        bool indoors = player_is_indoors != 0;
        // (as TileDetect.Player_TileDetectNearby)
        for (int corner = 0; corner < 4; corner++)
        {
            byte tile = TileDetect.TileNear((corner & 1) * 15, 8 + (corner >> 1) * 15);
            var kind = KindOf(tile, indoors);
            if (Rank(kind) > Rank(worst)) worst = kind;
        }
        return worst;
    }

    private static int Rank(Kind kind) => kind switch { Kind.Slope => 8, Kind.Wall or Kind.Door or Kind.Ledge => 9, _ => (int)kind };

    /// <summary>He comes down here: into the water or the pit under him, or on his feet. True: the game has him.</summary>
    public static bool Land()
    {
        link_z_coord = 0xffff;
        link_actual_vel_z = 0xff;
        if (KindOf(TileDetect.TileNear(8, 16), player_is_indoors != 0) == Kind.Water)
        {
            link_player_handler_state = Player.kPlayerState_Swimming;
            Player.Link_SetToDeepWater();
            Player.Link_ResetSwordAndItemUsage();
            Player.Link_ForceUnequipCape_quietly();
            Ancilla.AncillaAdd_Splash(21, 0);
            return true;
        }
        TileDetect.Player_TileDetectNearby();
        if ((tiledetect_pit_tile & 0xf) == 0)
            return false;
        byte_7E005C = 9;
        link_this_controls_sprite_oam = 0;
        player_near_pit_state = 1;
        link_speed_setting = 4;
        link_player_handler_state = Player.kPlayerState_FallingIntoHole;
        return true;
    }

    /// <summary>Nothing harms him (or what may again).</summary>
    public static void Untouched(bool on)
    {
        if (on)
            link_disable_sprite_damage = kUntouched;
        else if (link_disable_sprite_damage == kUntouched)
            link_disable_sprite_damage = 0;
    }

    /// <summary>It is over: he stands.</summary>
    public static void End()
    {
        Untouched(false);
        if (link_player_handler_state != Player.kPlayerState_Ground || link_auxiliary_state != 0)
            return;
        link_z_coord = 0xffff;
        link_actual_vel_x = link_actual_vel_y = 0;
        link_x_vel = link_y_vel = 0;
        link_direction = 0;
        link_animation_steps = 0;
        link_subpixel_x = link_subpixel_y = 0;
    }
}
