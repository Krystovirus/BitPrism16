using System;
using System.Collections.Generic;
using Triforge.Snes;
using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port: sprites drawn as in another room than the one that is loaded. The game has one room's sprite sheets in the video memory at a time:
/// in a big room those of the room Link came in by, which the others' creatures may not be in. One of them is drawn with a bank of its room's
/// (<see cref="Ppu.AreaBank"/>, as the open world's neighbouring areas): the sheets, and if asked the colors.
/// </summary>
public static class RoomPictures
{
    // The room a mod had a sprite drawn as in, by slot (a state keeps it).
    private static readonly Dictionary<int, int> s_from = new();

    // The banks, by what makes them: the sheets (0: left as it is) and the three palettes that change from room to room (-1: the game's own).
    private static readonly Dictionary<(int, int, int, int), Ppu.AreaBank> s_banks = new();
    private static readonly ushort[] s_colors = new ushort[128];   // the sprites' colors their rows were made with
    private static byte[] s_ramCopy = Array.Empty<byte>();

    /// <summary>The room a mod has sprite <paramref name="k"/> drawn as in, -1: none.</summary>
    public static int Of(int k) => s_from.GetValueOrDefault(k, -1);

    public static void Set(int k, int room)
    {
        if (room < 0)
            s_from.Remove(k);
        else
            s_from[k] = room;
    }

    /// <summary>A room is loaded: its sprites are as it has them.</summary>
    public static void Clear() => s_from.Clear();

    /// <summary>What <see cref="Set"/> asked, for a save state: slot, room, slot, room...; null: none.</summary>
    public static int[] Save()
    {
        if (s_from.Count == 0)
            return null;
        var kept = new List<int>();
        foreach (var (k, room) in s_from)
        {
            kept.Add(k);
            kept.Add(room);
        }
        return kept.ToArray();
    }

    /// <summary>Puts back what <see cref="Save"/> gave.</summary>
    public static void Restore(int[] kept)
    {
        s_from.Clear();
        for (int i = 0; kept != null && i + 1 < kept.Length; i += 2)
            s_from[kept[i]] = kept[i + 1];
    }

    /// <summary>Slot <paramref name="k"/> has a new sprite: made by sprite <paramref name="maker"/> (-1: none), drawn as that one is.</summary>
    public static void Spawned(int k, int maker)
    {
        if (s_from.Count != 0)
            Set(k, maker >= 0 && maker != k ? Of(maker) : -1);
    }

    /// <summary>Two slots' sprites exchanged.</summary>
    public static void SlotsSwapped(int a, int b)
    {
        if (s_from.Count == 0)
            return;
        int ofA = Of(a), ofB = Of(b);
        Set(a, ofB);
        Set(b, ofA);
    }

    /// <summary>The bank sprite <paramref name="k"/> draws with, null: what is in the video memory is its own.</summary>
    public static Ppu.AreaBank BankOf(int k)
    {
        if (player_is_indoors == 0)
            return null;
        if (s_from.Count != 0 && Of(k) is >= 0 and int from)
            return Bank(from, true);
        return DungBigRoom.LooksAsIn(k, out bool colors) is >= 0 and int room ? Bank(room, colors) : null;
    }

    private static Ppu.AreaBank Bank(int room, bool colors)
    {
        int header = RoomStore.Header(room);
        int set = (byte)(Assets.GetAssetU8(Assets.kDungeonRoomHeaders_idx, header + 3) + 0x40);   // (Dungeon_LoadHeader)
        int from = GameHost.Enemies.PalettesFrom(room);   // (a mod's room whose sprites take another palette's colors: a boss moved)
        var (sp0, sp5, sp6) = Dungeon.SpritePalettesOf(from >= 0 ? from : Assets.GetAssetU8(Assets.kDungeonRoomHeaders_idx, header + 1));
        if (from < 0 && VersionTables.Bytes("kRoomSpritePalettes", null) is { } own && room * 3 + 2 < own.Length)
            (sp0, sp5, sp6) = (own[room * 3], own[room * 3 + 1], own[room * 3 + 2]);   // a hack whose rooms each name their sprites' colors
        if (!colors || (sp0, sp5, sp6) == (palette_sp0l, palette_sp5l, palette_sp6l))
            sp0 = sp5 = sp6 = -1;
        if (sp0 < 0 && IsLoaded(set))
            return null;
        if (!s_banks.TryGetValue((set, sp0, sp5, sp6), out var bank))
            s_banks[(set, sp0, sp5, sp6)] = bank = Build(set, sp0, sp5, sp6);
        return bank;
    }

    // The set's sheets are those in the video memory (a 0: the game leaves what is there).
    private static bool IsLoaded(int set)
    {
        bool Is(int i, int now) => LoadGfx.kSpriteTilesets[set, i] is var sheet && (sheet == 0 || sheet == now);
        return Is(0, sprite_gfx_subset_0) && Is(1, sprite_gfx_subset_1) && Is(2, sprite_gfx_subset_2) && Is(3, sprite_gfx_subset_3);
    }

    // The game's own code run on the memory, which is put back after (as OpenWorld.BuildBank).
    private static Ppu.AreaBank Build(int set, int sp0, int sp5, int sp6)
    {
        if (s_ramCopy.Length != g_ram.Length)
            s_ramCopy = new byte[g_ram.Length];
        Buffer.BlockCopy(g_ram, 0, s_ramCopy, 0, g_ram.Length);
        var bank = new Ppu.AreaBank { ObjLeft = LoadGfx.SpriteSheetsLeft(set) };
        try
        {
            sprite_graphics_index = (byte)set;
            LoadGfx.LoadSpriteSheets();
            for (int i = 0; i < Ppu.AreaBank.ObjWords; i++)
                bank.ObjChars[i] = (ushort)(g_ram[0x10000 + i * 2] | g_ram[0x10001 + i * 2] << 8);
            for (int i = 0; i < 256; i++)
                Set_aux_palette_buffer(i, 0xffff);
            if (sp0 >= 0)
            {
                (palette_sp0l, palette_sp5l, palette_sp6l) = ((byte)sp0, (byte)sp5, (byte)sp6);
                LoadGfx.LoadSpriteAuxPalettes();
            }
            for (int i = 0; i < 256; i++)
                if (Get_aux_palette_buffer(i) is var c && c == 0xffff)
                    bank.Kept[i] = true;   // (the game's own: BeforeDraw)
                else
                    bank.Colors[i] = (ushort)(c & 0x7fff);
        }
        finally
        {
            Buffer.BlockCopy(s_ramCopy, 0, g_ram, 0, g_ram.Length);
        }
        Follow(bank, PaletteFade.Wanted[0x80..]);
        return bank;
    }

    /// <summary>Before the PPU draws (after <see cref="PaletteFade"/>): the colors a room's palette does not have are the game's own of now.</summary>
    public static void BeforeDraw()
    {
        if (s_banks.Count == 0 || player_is_indoors == 0)
            return;
        var now = PaletteFade.Wanted[0x80..];
        if (now.SequenceEqual(s_colors))
            return;
        now.CopyTo(s_colors);
        foreach (var bank in s_banks.Values)
            Follow(bank, now);
    }

    private static void Follow(Ppu.AreaBank bank, ReadOnlySpan<ushort> now)
    {
        for (int i = 0; i < 128; i++)
            if (bank.Kept[0x80 + i])
                bank.Colors[0x80 + i] = now[i];
        bank.MakeRows();
    }
}
