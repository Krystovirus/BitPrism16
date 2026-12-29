using System;
using System.Collections.Generic;
using Triforge.Snes;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port customisation, the open world (<see cref="OpenWorld"/>): the trees at an area's border that stand before a cliff of the
/// next one. The game has a tree's round side only on grass, so <see cref="OwBorders"/> has nothing to put there and the tree
/// was cut in a straight line. Here the tile of the tree's side is laid over the cliff's, without its grass, each frame and
/// from the graphics and colors the game shows there. Only the picture: the map and what Link can walk on stay the cliff's.
/// </summary>
public static partial class OwBlends
{
    // In tiles of the whole world, the same in both: the cliff's map16 tile, the tree's side laid over it, and the tree's tile
    // beside it, to the left or the right. Where the map has others (one changed in the editor, a mod's) nothing is laid.
    private static readonly (int X, int Y, ushort Cliff, ushort Side, ushort Tree, bool IsTreeLeft)[] s_places =
    {
        (33, 75, 0x3d5, 0x7b, 0x13, true), (33, 76, 0xc9, 0x7c, 0x00, true),
        (32, 170, 0x3d5, 0x7b, 0x13, true), (32, 171, 0xc9, 0x7c, 0x00, true),
        (63, 164, 0x3d7, 0xb9, 0x11, false), (63, 165, 0xc9, 0xbe, 0x01, false),
        (63, 170, 0x3d7, 0xb9, 0x11, false), (63, 171, 0xc9, 0xbe, 0x01, false),
    };

    private static readonly Dictionary<long, Ppu.ExtBgTile> s_tiles = new();
    private static readonly Ppu.ExtBgTile[] s_made = MakeTiles(s_places.Length * 4);
    private static readonly ushort[] s_side = new ushort[256], s_quarter = new ushort[64];
    private static readonly byte[] s_sideIndex = new byte[256], s_quarterIndex = new byte[64];   // (the colors' places in the palettes)
    private static readonly bool[] s_isGrass = new bool[256];
    private static readonly Stack<int> s_next = new();

    private static Ppu.ExtBgTile[] MakeTiles(int count)
    {
        var tiles = new Ppu.ExtBgTile[count];
        for (int i = 0; i < tiles.Length; i++)
            tiles[i] = new Ppu.ExtBgTile { Pixels = new ushort[64] };
        return tiles;
    }

    /// <summary>Before the PPU draws, with the areas' banks set: the blended tiles near the picture made for this frame.</summary>
    public static void BeforeDraw(Ppu ppu, bool on)
    {
        s_tiles.Clear();
        if (on && !ParallelWorlds.On)   // (all of it for places of the game's own map)
        {
            for (int i = 0; i < s_places.Length; i++)
                Lay(ppu, i);
            LayWoods(ppu);
            LayEdges(ppu);
        }
        ppu.extGroundTiles = s_tiles.Count != 0 ? s_tiles : null;
        if (s_tiles.Count != 0)
            (ppu.extBgWorldX[1], ppu.extBgWorldY[1]) = (Ram.BG2HOFS_copy2, Ram.BG2VOFS_copy2);
    }

    private static void Lay(Ppu ppu, int place)
    {
        var (tileX, tileY, cliff, side, tree, isTreeLeft) = s_places[place];
        int x = tileX * 16, y = tileY * 16;
        if (IsNear(x, y) && OpenWorld.TryRead(x, y, out ushort at) && at == cliff
            && OpenWorld.TryRead(isTreeLeft ? x - 16 : x + 16, y, out at) && at == tree)
            LayTree(ppu, x, y, cliff, side, isTreeLeft ? kRight : kLeft, s_made.AsSpan(place * 4, 4));
    }

    // Whether a tile at a world place can be on the picture, the widest one and the wide camera's shift included.
    private static bool IsNear(int x, int y)
    {
        int side = 2 * Math.Max(ZeldaRtl.Env.ppu.extraLeftRight, Ppu.kPpuExtraLeftRight), rows = ZeldaRtl.Env.ppu.extraBottomMax;
        return x - Ram.BG2HOFS_copy2 > -side && x - Ram.BG2HOFS_copy2 < 256 + side
            && y - Ram.BG2VOFS_copy2 > -160 - rows && y - Ram.BG2VOFS_copy2 < 400 + rows;
    }

    // The sides of a tree's tile where what is under it shows.
    private const int kLeft = 1, kRight = 2, kTop = 4;

    /// <summary>The tile under a tree: the trees already laid there.</summary>
    public const int kOnTop = -2;

    // The top of a tunnel into the woods, and the gap between two treetops with leaves in it.
    private const int kTunnelTop = 0x32b, kTunnelTopRight = 0x32c, kTreetopGap = 0xc;

    /// <summary>Tiles with leaves behind them, in several colors: all of it above their black outline is what is behind.</summary>
    public static bool IsCutAtBlack(int tile) => tile is kTunnelTop or kTunnelTopRight or kTreetopGap;

    /// <summary>A pixel of a tree's tile (16 x 16) that is the grass around it: a corner of it, not one on the tree's outline.
    /// Of a tile cut at its black (<see cref="IsCutAtBlack"/>), one of its black.</summary>
    public static int GrassAt(int tree, int sides) =>
        tree switch { kTunnelTop => 255, kTunnelTopRight => 240, kTreetopGap => 80, 0x89 => 240, 0x76 or 0x9c => 255, 0x78 or 0x7e => 15, _ => (sides & kRight) != 0 ? 15 : 0 };

    // A tile's 16 x 16 colors at a world place, into s_side.
    private static void ReadSide(Ppu ppu, int tile, int x, int y)
    {
        for (int q = 0; q < 4; q++)
        {
            int qx = q % 2 * 8, qy = q / 2 * 8;
            ppu.GroundColors(OpenWorld.TreeEntry(Entry(tile, q), x, y), x + qx, y + qy, s_quarter, s_quarterIndex);
            for (int i = 0; i < 64; i++)
            {
                int to = (qy + i / 8) * 16 + qx + i % 8;
                (s_side[to], s_sideIndex[to]) = (s_quarter[i], s_quarterIndex[i]);
            }
        }
    }

    private static void LayTree(Ppu ppu, int x, int y, int under, int tree, int sides, Span<Ppu.ExtBgTile> made)
    {
        ReadSide(ppu, tree, x, y);
        FindGrass(tree, sides);
        for (int q = 0; q < 4; q++)
        {
            int qx = q % 2 * 8, qy = q / 2 * 8;
            var tile = made[q];
            if (under == kOnTop)
            {
                if (!s_tiles.TryGetValue(Ppu.ExtBgKey(x + qx >> 3, y + qy >> 3), out tile))
                    return;
            }
            else
            {
                int entry = Entry(under, q);
                ppu.GroundColors(entry, x + qx, y + qy, tile.Pixels);
                tile.High = (entry & 0x2000) != 0;
            }
            tile.High |= (Entry(tree, q) & 0x2000) != 0 && tree is not (kTunnelTop or kTunnelTopRight);   // (Link goes under it)
            for (int i = 0; i < 64; i++)
            {
                int from = (qy + i / 8) * 16 + qx + i % 8;
                if (!s_isGrass[from])
                    tile.Pixels[i] = s_side[from];
            }
            s_tiles[Ppu.ExtBgKey(x + qx >> 3, y + qy >> 3)] = tile;
        }
    }

    // The grass around the tree: joined to the sides away from the tree (a tree has pixels of that color too). It is one color of the palette in one 8 x 8 tile and see-through in the next, where the backdrop is the grass.
    private static void FindGrass(int tree, int sides)
    {
        int grass = s_sideIndex[GrassAt(tree, sides)];
        bool isCutAtBlack = IsCutAtBlack(tree);
        Array.Clear(s_isGrass);
        for (int i = 0; i < 16; i++)
        {
            if ((sides & kLeft) != 0)
                Take(0, i);
            if ((sides & kRight) != 0)
                Take(15, i);
            if ((sides & kTop) != 0)
                Take(i, 0);
        }
        while (s_next.TryPop(out int at))
        {
            int x = at % 16, y = at / 16;
            Take(x - 1, y);
            Take(x + 1, y);
            Take(x, y - 1);
            Take(x, y + 1);
        }

        void Take(int x, int y)
        {
            int at = y * 16 + x;
            if ((uint)x >= 16 || (uint)y >= 16 || s_isGrass[at] || (s_sideIndex[at] == grass || s_side[at] == 0) == isCutAtBlack)
                return;
            s_isGrass[at] = true;
            s_next.Push(at);
        }
    }

    /// <summary>The trees laid over other tiles in a whole world's map (256 x 256 map16), for the HD world maps: the place, the
    /// tile under the tree (kOnTop: the trees given before for that place), the tree's and its sides that show what is under it.</summary>
    public static IEnumerable<(int X, int Y, int Under, int Tree, int Sides)> OnMap(bool isDark, int[] map)
    {
        if (ParallelWorlds.On)
            yield break;
        foreach (var (x, y, cliff, side, tree, isTreeLeft) in s_places)
            if (map[y * 256 + x] == cliff && map[y * 256 + (isTreeLeft ? x - 1 : x + 1)] == tree)
                yield return (x, y, cliff, side, isTreeLeft ? kRight : kLeft);
        foreach (var (x, y, light, dark, under, tree, sides) in s_woodsTrees)
            if (map[y * 256 + x] == (isDark ? dark : light))
                yield return (x, y, under == -1 ? map[y * 256 + x] : under, tree, sides);
    }

    private static int Entry(int map16, int quarter) => Assets.GetAssetU16(Assets.kMap16ToMap8_idx, map16 * 4 + quarter);
}
