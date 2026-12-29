using System;
using System.Collections.Generic;
using Triforge.Snes;

namespace Triforge.ZeldaGame;

// North and west of the Eastern Palace and the Palace of Darkness. The ground there ended in straight lines at the areas'
// border; OwBorders now ends it at its own edge, each level of it above the palace's. Where the game has no tile for that, here
// is a part of one laid over the map's: the edge of the ground along a cliff's top, the foot of one, and the back of the
// palace's roof (its front edge upside down).
public static partial class OwBlends
{
    // In tiles of the whole world: the first place and how many across and down, the map16 tile there in the Light and in the
    // Dark World, the one laid over it in each, the part of it (in pixels), and whether it is upside down.
    private static readonly (byte X, byte Y, byte Wide, byte High, ushort Light, ushort Dark, ushort LightPart, ushort DarkPart,
        byte Left, byte Top, byte Right, byte Bottom, bool IsUpsideDown)[] s_edges =
    {
        (223, 94, 1, 1, 0xc8, 0xc8, 0xcc, 0xcc, 0, 12, 16, 16, false),
        (224, 94, 1, 1, 0x153, 0x153, 0xcc, 0xcc, 0, 12, 16, 16, false),
        (226, 95, 1, 1, 0x179, 0x179, 0xd1, 0xd1, 0, 10, 16, 16, false),
        (226, 95, 1, 1, 0x179, 0x179, 0x16c, 0x16c, 9, 5, 16, 16, false),
        (230, 95, 1, 1, 0x236, 0x236, 0x16c, 0x16c, 0, 5, 16, 16, false),
        (231, 95, 16, 1, 0x233, 0x233, 0xd1, 0xd1, 0, 8, 16, 16, false),
        (247, 95, 1, 1, 0x235, 0x235, 0x16c, 0x16c, 0, 5, 16, 16, false),
        (238, 96, 1, 1, 0x57a, 0xa7b, 0x57f, 0xa81, 0, 0, 16, 16, true),
        (239, 96, 13, 1, 0x57b, 0xa7c, 0x57f, 0xa81, 0, 0, 16, 16, true),
        (252, 96, 1, 1, 0x57c, 0xa7d, 0x57f, 0xa81, 0, 0, 16, 16, true),
        (238, 96, 1, 1, 0x57a, 0xa7b, 0x585, 0xa85, 0, 0, 8, 16, true),
        (252, 96, 1, 1, 0x57c, 0xa7d, 0x585, 0xa85, 8, 0, 16, 16, true),
        (190, 116, 1, 1, 0xc5, 0xc5, 0xa5, 0xa5, 6, 0, 16, 16, false),
        (191, 116, 1, 1, 0xa5, 0xa5, 0x21c, 0x21c, 12, 0, 16, 16, false),
        (191, 142, 1, 1, 0x16d, 0x16d, 0x1ed, 0x1ed, 8, 0, 16, 16, false),
        (191, 143, 1, 5, 0x237, 0x237, 0x21c, 0x21c, 8, 0, 16, 16, false),
    };

    private static readonly Ppu.ExtBgTile[] s_edgesMade = MakeTiles(CountEdges() * 4);

    private static int CountEdges()
    {
        int count = 0;
        foreach (var edge in s_edges)
            count += edge.Wide * edge.High;
        return count;
    }

    private static void LayEdges(Ppu ppu)
    {
        bool isDark = (Ram.overworld_area_index & 0x40) != 0;
        int made = 0;
        foreach (var (left, top, wide, high, light, dark, lightPart, darkPart, x0, y0, x1, y1, isUpsideDown) in s_edges)
            for (int i = 0; i < wide * high; i++, made += 4)
            {
                int x = (left + i % wide) * 16, y = (top + i / wide) * 16;
                if (IsNear(x, y) && OpenWorld.TryRead(x, y, out ushort at) && at == (isDark ? dark : light))
                    LayPart(ppu, x, y, at, isDark ? darkPart : lightPart, (x0, y0, x1, y1), isUpsideDown, s_edgesMade.AsSpan(made, 4));
            }
    }

    private static void LayPart(Ppu ppu, int x, int y, int under, int over, (int Left, int Top, int Right, int Bottom) part, bool isUpsideDown,
        Span<Ppu.ExtBgTile> made)
    {
        ReadSide(ppu, over, x, y);
        for (int q = 0; q < 4; q++)
        {
            int qx = q % 2 * 8, qy = q / 2 * 8;
            long key = Ppu.ExtBgKey(x + qx >> 3, y + qy >> 3);
            // (one part may lie on another)
            if (!s_tiles.TryGetValue(key, out var tile))
            {
                int entry = Entry(under, q);
                s_tiles[key] = tile = made[q];
                ppu.GroundColors(entry, x + qx, y + qy, tile.Pixels);
                tile.High = (entry & 0x2000) != 0;
            }
            for (int i = 0; i < 64; i++)
            {
                int px = qx + i % 8, py = qy + i / 8;
                if (px >= part.Left && px < part.Right && py >= part.Top && py < part.Bottom)
                    tile.Pixels[i] = s_side[(isUpsideDown ? 15 - py : py) * 16 + px];
            }
        }
    }

    /// <summary>The same in a whole world's map (256 x 256 map16), for the HD world maps: the place, the tile laid over the
    /// map's, the part of it (in pixels) and whether it is upside down.</summary>
    public static IEnumerable<(int X, int Y, int Tile, int Left, int Top, int Right, int Bottom, bool IsUpsideDown)> EdgesOnMap(bool isDark, int[] map)
    {
        if (ParallelWorlds.On)
            yield break;
        foreach (var edge in s_edges)
            for (int i = 0; i < edge.Wide * edge.High; i++)
            {
                int x = edge.X + i % edge.Wide, y = edge.Y + i / edge.Wide;
                if (map[y * 256 + x] == (isDark ? edge.Dark : edge.Light))
                    yield return (x, y, isDark ? edge.DarkPart : edge.LightPart, edge.Left, edge.Top, edge.Right, edge.Bottom, edge.IsUpsideDown);
            }
    }
}
