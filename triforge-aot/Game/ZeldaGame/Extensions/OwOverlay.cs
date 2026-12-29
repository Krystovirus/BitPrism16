using System;
using Triforge.Snes;
using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port customisation, the open world (<see cref="OpenWorld"/>): the fog and the canopy of the Lost Woods, the fog of the Skull
/// Woods and the rain of the swamp end softly at the border of their area. The game has one overlay for the whole picture
/// (BG1, added at half strength), so an area with one could not be shown beside its neighbours. Here the port lays it over the
/// picture itself, as strong at each place of the world as that place lies in the area: the same from both sides, so nothing
/// changes as Link walks over the border. Deep in the area it is the game's own overlay to the pixel.
/// </summary>
public static class OwOverlay
{
    private const int kWorld = 4096, kMapSize = 512, kFar = kWorld / 4;   // (the woods and the swamp are both a quarter of the world wide and high)
    private const int kFog = 0x9d, kCanopy = 0x9e, kNone = 0x96;
    public const int kRain = 0x9f;

    // From where to where the overlay grows, in pixels into its area from the border (below 0: in the neighbours).
    private const int kWoodsFrom = -56, kWoodsTo = 120, kRainFrom = -96, kRainTo = 128;

    private static readonly Ppu.PlacedOverlay s_overlay = new() { Pixels = new byte[kMapSize * kMapSize], WeightX = new ushort[kWorld], WeightY = new ushort[kWorld] };
    private static readonly byte[] s_ramCopy = new byte[g_ram.Length];
    private static int s_drawn = -1, s_weighed = -1;   // the overlay and world s_overlay's picture and weights are for
    private static Ppu.AreaBank s_drawnBank;

    // The overlay's scroll where the game keeps none, Link being in an area without it: as the game's registers, 16.16.
    private static uint s_scrollX, s_scrollY;
    private static int s_cameraX, s_cameraY;

    private static bool IsWoods(int area) => (area & 0x3f) == 0;
    private static bool IsSwamp(int area) => (area & 0x7f) == 0x70;

    /// <summary>The story's rain falls over the whole world: the game's own overlay everywhere.</summary>
    public static bool IsRainEverywhere => GameHost.StoryAnswer(GameHost.kStoryRain, GameHost.Story.WorldStep() < 2);

    /// <summary>The overlay an area has now (Overworld_LoadOverlays2), 0x96: none.</summary>
    private static int OverlayOf(int area) =>
        ParallelWorlds.On ? kNone :   // (other areas have them there: OpenWorld.OverlayKind)
        IsWoods(area) ? (area & 0x40) == 0 && (Get_save_ow_event_info(0x80) & 0x40) != 0 ? kCanopy : kFog
        : IsSwamp(area) && (Get_save_ow_event_info(0x70) & 0x20) == 0 ? kRain : kNone;

    /// <summary>An area has the woods' fog now (not the canopy that takes its place in the Lost Woods, the Master Sword taken).</summary>
    public static bool IsFoggy(int area) => OverlayOf(area) == kFog;

    /// <summary>An area has the swamp's rain now.</summary>
    public static bool IsRainy(int area) => OverlayOf(area) == kRain;

    // The area with an overlay the picture shows a part of or is near to, -1: none.
    private static int AreaNear()
    {
        const int kNear = 512;
        int world = overworld_area_index & 0x40;
        if (BG2HOFS_copy2 >= kFar + kNear)
            return -1;
        return BG2VOFS_copy2 < kFar + kNear ? world
            : world != 0 && BG2VOFS_copy2 + kNear >= kWorld - kFar ? 0x70 : -1;
    }

    /// <summary>The overlay laid over the picture this frame (0: none), wherever Link is.</summary>
    public static int Shown { get; private set; }

    /// <summary>
    /// The overlay's edge for the HD effects' own mist and rain: in each direction how much of it a world pixel adds, and
    /// how much the world's corner has (0 to 1, then eased as the overlay's: 3t² - 2t³). None shown: all of it everywhere.
    /// </summary>
    public static ((float X, float Y) PerPixel, (float X, float Y) AtCorner) Edge
    {
        get
        {
            if (Shown == 0)
                return ((0, 0), (1, 1));
            var (from, to) = Shown == kRain ? (kRainFrom, kRainTo) : (kWoodsFrom, kWoodsTo);
            float step = 1f / (to - from), end = (kFar - from) * step;
            return Shown == kRain ? ((-step, step), (end, (kFar - kWorld - from) * step)) : ((-step, -step), (end, end));
        }
    }

    // ---- The picture ----

    /// <summary>Before the PPU draws, with the areas' banks set.</summary>
    public static void BeforeDraw(Ppu ppu, bool on, Ppu.AreaBank woods, Ppu.AreaBank swamp)
    {
        ppu.placedOverlay = null;
        Shown = 0;
        // (walking, a door of the overworld, out of the water: any other submodule loads or changes the overlay itself)
        if (!on || ppu.mode != 1 || IsRainEverywhere || main_module_index == 9 && submodule_index is not (0 or 9 or 10 or 11 or 12 or 42 or 45))
            return;
        int area = AreaNear(), id = area < 0 ? kNone : OverlayOf(area);
        var bank = area >= 0 && IsSwamp(area) ? swamp : woods;
        if (id == kNone || bank == null)
            return;
        bool isLive = IsLive(id);
        if (!isLive && (overworld_area_index == area || TS_copy != 0))
            return;   // (the game shows something else there)
        if (s_drawn != id || s_drawnBank != bank)
            Draw(ppu, id, bank);
        Weigh(id, area);

        var o = s_overlay;
        for (int i = 0; i < o.Colors.Length; i++)
            o.Colors[i] = ppu.ColorOf(bank, i);
        int x = isLive ? ppu.bgLayer[0].hScroll : (int)(s_scrollX >> 16), y = isLive ? ppu.bgLayer[0].vScroll : (int)(s_scrollY >> 16);
        // The wide camera's shift moves it as the camera does: the fog not at all, the canopy by a quarter, the rain by half.
        int part = id == kFog ? 0 : id == kCanopy ? 1 : 2;
        o.IsOnGround = id == kFog && Config.Instance.EnhAtmosphere;   // (ZeldaRtl: the fog pinned to the ground)
        // (a larger picture's, a mod's camera farther away: what it has more of the world lies around it)
        int moreX = ppu.Grown ? ppu.viewShiftX - ppu.ownShiftX : 0, moreY = ppu.Grown ? ppu.viewShiftY - ppu.ownShiftY : 0;
        // To the quarter of a pixel, as the game's own layer (ZeldaRtl.ShiftBg1): its scroll and the camera's shift cut to whole
        // pixels each on its own, it trembled by a pixel where the camera moves in a wide picture that stands still.
        if (isLive && part != 0)
            (o.X, o.Y) = (x + ppu.bg1ShiftX, y - ppu.bg1ShiftY);
        else
        {
            // (a picture between two frames: on its own camera)
            int partX = part == 0 ? 0 : (int)(s_scrollX >> 14 & 3) + (ppu.interpOn ? ppu.interpH[1] * part : 0);
            int partY = part == 0 ? 0 : (int)(s_scrollY >> 14 & 3) + (ppu.interpOn ? ppu.interpV[1] * part : 0);
            o.X = x + ((ppu.viewShiftX - moreX) * part + partX >> 2) + moreX;
            o.Y = y + (partY - (ppu.viewShiftY - moreY) * part >> 2) - moreY;
        }
        o.IsHalf = !isLive || (CGADSUB_copy & 0x40) != 0;   // (not half: the rain's lightning)
        o.ReplacesGame = isLive;
        ppu.placedOverlay = o;
        Shown = id;
    }

    private static bool IsLive(int id) => (byte)overlay_index == id && TS_copy == 1 && (CGADSUB_copy & 0xbf) == 0x32;

    private static void Weigh(int id, int area)
    {
        if (s_weighed == (id << 8 | area))
            return;
        s_weighed = id << 8 | area;
        var (from, to) = id == kRain ? (kRainFrom, kRainTo) : (kWoodsFrom, kWoodsTo);
        for (int i = 0; i < kWorld; i++)
        {
            s_overlay.WeightX[i] = Weight(kFar - i);
            s_overlay.WeightY[i] = Weight(IsSwamp(area) ? i - (kWorld - kFar) : kFar - i);
        }

        ushort Weight(int into)
        {
            float t = Math.Clamp((into - from) / (float)(to - from), 0f, 1f);
            return (ushort)(t * t * (3 - 2 * t) * 256 + 0.5f);
        }
    }

    // The overlay's 512 x 512 pixels: the game's own code builds its map (Overworld_LoadOverlays2) in the RAM, which is put back.
    private static void Draw(Ppu ppu, int id, Ppu.AreaBank bank)
    {
        s_drawn = id;
        s_drawnBank = bank;
        var map = new ushort[0x1000];
        Buffer.BlockCopy(g_ram, 0, s_ramCopy, 0, g_ram.Length);
        try
        {
            overworld_screen_index = (ushort)id;
            map16_load_src_off = 0x390;
            map16_load_var2 = (ushort)(((map16_load_src_off - 0x400) & 0xf80) >> 7);
            map16_load_dst_off = (ushort)(((map16_load_src_off - 0x10) & 0x3e) >> 1);
            Overworld.LoadOverworldOverlay();
            for (int part = 0; part < 0x40; part++)   // (as NMI_HandleArbitraryTileMap copies them)
            {
                int to = BitConverter.ToUInt16(g_ram, kRam_Word7F4000 + part * 2);
                for (int i = 0; i < 0x40; i++)
                    map[to + i & 0xfff] = BitConverter.ToUInt16(g_ram, 0x12000 + part * 0x80 + i * 2);
            }
        }
        finally
        {
            Buffer.BlockCopy(s_ramCopy, 0, g_ram, 0, g_ram.Length);
        }
        var tile = new byte[64];
        for (int ty = 0; ty < 64; ty++)
            for (int tx = 0; tx < 64; tx++)
            {
                ppu.TileIndexes(bank, map[(ty >> 5) * 0x800 + (tx >> 5) * 0x400 + (ty & 31) * 32 + (tx & 31)], tile);
                for (int i = 0; i < 64; i++)
                    s_overlay.Pixels[(ty * 8 + i / 8) * kMapSize + tx * 8 + i % 8] = tile[i];
            }
    }

    // ---- The game's state ----

    /// <summary>Each frame of play: the overlay near the picture moves on while the game does not move it.</summary>
    public static void Tick()
    {
        int area = AreaNear(), id = area < 0 ? kNone : OverlayOf(area);
        int moveX = (short)(BG2HOFS_copy2 - s_cameraX), moveY = (short)(BG2VOFS_copy2 - s_cameraY);
        (s_cameraX, s_cameraY) = (BG2HOFS_copy2, BG2VOFS_copy2);
        if (id == kNone)
            return;
        if (IsLive(id))
        {
            s_scrollX = (uint)(BG1HOFS_copy2 << 16 | BG1HOFS_subpixel);
            s_scrollY = (uint)(BG1VOFS_copy2 << 16 | BG1VOFS_subpixel);
            return;
        }
        // As Overworld_OperateCameraScroll and OverworldOverlay_HandleRain move them.
        if (id == kFog)
        {
            s_scrollX += 0x2000;
            s_scrollY += 0x2000;
            return;
        }
        s_scrollX += (uint)(moveX << (id == kCanopy ? 14 : 15));
        s_scrollY += (uint)(moveY << 15);
        if (id == kRain && (frame_counter & 3) == 0)
        {
            move_overlay_ctr = (byte)(move_overlay_ctr + 1 & 3);
            if ((move_overlay_ctr & 1) == 0)
                s_scrollX += 256u << 16;
            else
                s_scrollY += 256u << 16;
        }
    }

    /// <summary>
    /// The pyramid's sky: a picture (BG1) on a black backdrop, there with Link on the pyramid only. Everywhere else the backdrop
    /// is the ground's color, seen around the trees, as Overworld_SetFixedColAndScroll sets both where the game loads an area.
    /// </summary>
    public static void ShowSky(bool isSky)
    {
        if (submodule_index != 0 || IsRainEverywhere)
            return;
        if (TS_copy != (isSky ? 1 : 0))
            Set(isSky);
        // Below the pyramid only the picture's plain ground may be behind the trees: where the game puts it there, also after
        // Link came from the south, from further down than the area goes.
        if (isSky && BG2VOFS_copy2 >= 0x780)
            BG1VOFS_copy2 = 0x6c0;
    }

    private static void Set(bool isSky)
    {
        if (isSky)
            Overworld.Overworld_SetFixedColAndScroll();
        else
        {
            ushort ground = GameHost.World.GroundColor(VersionTables.Word("kSetFixedCol_Dark", 0x2A32));
            Set_main_palette_buffer(0, ground);
            Set_aux_palette_buffer(0, ground);
            Set_main_palette_buffer(32, ground);
            Set_aux_palette_buffer(32, ground);
            flag_update_cgram_in_nmi++;
        }
        TS_copy = (byte)(isSky ? 1 : 0);
    }

    /// <summary>Link walked from one area into another with no transition: the overlay the game has there, going on from where it is seen.</summary>
    public static void OnSwitchArea(int from, int to)
    {
        if (OverlayOf(from) == OverlayOf(to))
            return;
        byte submodule = submodule_index, ambient = sound_effect_ambient, nmi = nmi_subroutine_index, isNmiOff = nmi_disable_core_updates;
        Overworld.Overworld_LoadOverlays2();
        Nmi.NMI_UpdateSubscreenOverlay();
        (submodule_index, nmi_subroutine_index, nmi_disable_core_updates) = (submodule, nmi, isNmiOff);
        byte sound = (byte)(Get_overworld_music(to) >> 4);
        sound_effect_ambient = sound != 0 ? sound : ambient;
        if (OverlayOf(to) == kNone)
            return;
        (BG1HOFS_copy2, BG1HOFS_subpixel) = ((ushort)(s_scrollX >> 16), (ushort)s_scrollX);
        (BG1VOFS_copy2, BG1VOFS_subpixel) = ((ushort)(s_scrollY >> 16), (ushort)s_scrollY);
        if (IsWoods(to))
            LoadGfx.DecodeAnimatedSpriteTile_variable(0x1e);   // (as Overworld_StartMosaicTransition)
    }
}
