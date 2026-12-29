using System;
using System.Collections.Generic;
using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port: what a few sprites keep by their slot in tables that have room for fewer slots than there are. The trail of a sprite
/// whose body follows its head, 32 places (Mini-Moldorm: slots 0-3; Swamola: slots 0-5), the place a Swamola heads for, a Chain
/// Chomp's chain and the floor under a sprite in a room with two layers (slots 0-15). The original game puts those sprites first in their room and in
/// the first slots outdoors, so its tables hold them all. One in a slot past them (another part of a mod's big room, a
/// sprite put anywhere) has its own here: it wrote over the others' places, and past the end of the memory it was taken away.
/// </summary>
public static class SpriteTrails
{
    /// <summary>The slots the game's own tables hold.</summary>
    public const int MoldormSlots = 4, SwamolaSlots = 6, ChompSlots = 16, FloorSlots = 16;
    private const int kPlaces = 32;
    private const byte kMoldorm = 0x18, kSwamola = 0xcf, kChomp = 0xca;

    // slot -> the x of each place, then the y
    private static readonly Dictionary<int, ushort[]> s_trails = new();
    // slot -> where a Swamola heads for (x, y)
    private static readonly Dictionary<int, ushort[]> s_targets = new();
    private static readonly Dictionary<int, byte> s_floors = new();

    /// <summary>The whole trail where the sprite is.</summary>
    public static void Gather(int k)
    {
        if (!s_trails.TryGetValue(k, out var t))
            s_trails[k] = t = new ushort[kPlaces * 2];
        Array.Fill(t, Sprite.Sprite_GetX(k), 0, kPlaces);
        Array.Fill(t, Sprite.Sprite_GetY(k), kPlaces, kPlaces);
    }

    /// <summary>Place <paramref name="i"/> of the trail: where the sprite is now.</summary>
    public static void Put(int k, int i)
    {
        var t = Of(k);
        t[i & kPlaces - 1] = Sprite.Sprite_GetX(k);
        t[(i & kPlaces - 1) + kPlaces] = Sprite.Sprite_GetY(k);
    }

    /// <summary>Place <paramref name="i"/> of the trail.</summary>
    public static (ushort x, ushort y) At(int k, int i)
    {
        var t = Of(k);
        return (t[i & kPlaces - 1], t[(i & kPlaces - 1) + kPlaces]);
    }

    private static ushort[] Of(int k)
    {
        if (!s_trails.ContainsKey(k))
            Gather(k);   // (a state that did not have it: the body comes out of the head)
        return s_trails[k];
    }

    /// <summary>A Chain Chomp's chain, eight places a slot (chainchomp_x_hist, chainchomp_y_hist): <paramref name="pos"/> = slot * 8 + place.</summary>
    public static ref ushort ChainX(int pos) => ref Chain(pos, 0);
    public static ref ushort ChainY(int pos) => ref Chain(pos, 1);

    private static ref ushort Chain(int pos, int y)
    {
        if (pos < ChompSlots * 8)
            return ref System.Runtime.CompilerServices.Unsafe.As<byte, ushort>(ref g_ram[0x1fc00 + y * 0x100 + pos * 2]);
        return ref Of(pos >> 3)[(pos & 7) + y * kPlaces];
    }

    /// <summary>Where a Swamola heads for.</summary>
    public static void SetTarget(int k, int x, int y)
    {
        if (k >= SwamolaSlots)
            s_targets[k] = new[] { (ushort)x, (ushort)y };
        else
        {
            Set_swamola_target_x_lo(k, (byte)x); Set_swamola_target_x_hi(k, (byte)(x >> 8));
            Set_swamola_target_y_lo(k, (byte)y); Set_swamola_target_y_hi(k, (byte)(y >> 8));
        }
    }

    public static (ushort x, ushort y) Target(int k) =>
        k < SwamolaSlots ? ((ushort)(Get_swamola_target_x_hi(k) << 8 | Get_swamola_target_x_lo(k)),
                            (ushort)(Get_swamola_target_y_hi(k) << 8 | Get_swamola_target_y_lo(k)))
        : s_targets.TryGetValue(k, out var t) ? (t[0], t[1]) : (Sprite.Sprite_GetX(k), Sprite.Sprite_GetY(k));

    /// <summary>byte_7FFABC: the tile the sprite is over on the upper layer of a room with two.</summary>
    public static byte GetFloor(int k) => k < FloorSlots ? Get_byte_7FFABC(k) : s_floors.GetValueOrDefault(k);
    public static void SetFloor(int k, byte tile) { if (k < FloorSlots) Set_byte_7FFABC(k, tile); else s_floors[k] = tile; }

    /// <summary>Two slots' sprites about to be exchanged: their trails too, between the game's tables and these.</summary>
    internal static void Swap(int a, int b)
    {
        var (ta, tb) = (Read(a), Read(b));
        Write(b, ta);
        Write(a, tb);
        byte fa = GetFloor(a);
        SetFloor(a, GetFloor(b));
        SetFloor(b, fa);
    }

    private static (byte type, ushort[] trail, (ushort x, ushort y) target)? Read(int k)
    {
        byte type = sprite_type[k];
        if (sprite_state[k] == 0 || ExtSpriteSlots.IsMods(k) || type is not (kMoldorm or kSwamola or kChomp))
            return null;
        var t = new ushort[kPlaces * 2];
        for (int i = 0, j = k * kPlaces; i < kPlaces; i++, j++)
            (t[i], t[i + kPlaces]) = type == kChomp ? (ChainX(k * 8 + (i & 7)), ChainY(k * 8 + (i & 7)))
                : k >= (type == kMoldorm ? MoldormSlots : SwamolaSlots) ? At(k, i)
                : type == kMoldorm ? ((ushort)(Get_moldorm_x_lo(j) | Get_moldorm_x_hi_(j) << 8), (ushort)(Get_moldorm_y_lo(j) | g_ram[0x1FD80 + j] << 8))
                : ((ushort)(Get_swamola_x_lo(j) | Get_swamola_x_hi(j) << 8), (ushort)(Get_swamola_y_lo(j) | Get_swamola_y_hi(j) << 8));
        return (type, t, type == kSwamola ? Target(k) : default);
    }

    private static void Write(int k, (byte type, ushort[] trail, (ushort x, ushort y) target)? of)
    {
        if (of is not var (type, t, target))
            return;
        if (k >= (type switch { kMoldorm => MoldormSlots, kSwamola => SwamolaSlots, _ => ChompSlots }))
            s_trails[k] = t;
        else if (type == kChomp)
            for (int i = 0; i < 8; i++)
                (ChainX(k * 8 + i), ChainY(k * 8 + i)) = (t[i], t[i + kPlaces]);
        else
            for (int i = 0, j = k * kPlaces; i < kPlaces; i++, j++)
                if (type == kMoldorm)
                {
                    Set_moldorm_x_lo(j, (byte)t[i]); Set_moldorm_x_hi_(j, (byte)(t[i] >> 8));
                    Set_moldorm_y_lo(j, (byte)t[i + kPlaces]); g_ram[0x1FD80 + j] = (byte)(t[i + kPlaces] >> 8);
                }
                else
                {
                    Set_swamola_x_lo(j, (byte)t[i]); Set_swamola_x_hi(j, (byte)(t[i] >> 8));
                    Set_swamola_y_lo(j, (byte)t[i + kPlaces]); Set_swamola_y_hi(j, (byte)(t[i + kPlaces] >> 8));
                }
        if (type == kSwamola)
            SetTarget(k, target.x, target.y);
    }

    internal static void Clear()
    {
        s_trails.Clear();
        s_targets.Clear();
        s_floors.Clear();
    }
}
