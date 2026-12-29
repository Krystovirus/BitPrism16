using System;
using System.Collections.Generic;
using System.Linq;

namespace Triforge.ZeldaGame;

/// <summary>
/// The places' names of Parallel Worlds for Triforge's world map (Effects: Place names): those its status display writes, read
/// from the player's own game data (kPw_PlaceNames, 20:A800, a line of 20 tiles for each area), each over its area.
/// </summary>
internal static class PwMapNames
{
    private const int kLine = 20, kArea = 512, kLetters = 12, kLineHigh = 74;

    private static (int X, int Y, string Name)[][] s_names;

    /// <summary>The Light World's, then the Dark World's: the name's middle in the world's pixels.</summary>
    public static (int X, int Y, string Name)[][] All => s_names ??= new[] { Of(0), Of(0x40) };

    /// <summary>The name of where Link is, as the status display has it (null: none).</summary>
    public static string Here() => Text(VersionTables.Words("kPw_PlaceNames", new ushort[kLine]), Hud.PwPlaceNumber());

    /// <summary>The name of an area (null: it has none).</summary>
    public static string OfArea(int area) => Text(VersionTables.Words("kPw_PlaceNames", new ushort[kLine]), area);

    /// <summary>The name of a dungeon: the one most of its entrances have, by its number (null: none).</summary>
    public static string OfDungeon(int dungeon)
    {
        ushort[] lines = VersionTables.Words("kPw_PlaceNames", new ushort[kLine]);
        byte[] ofEntrance = VersionTables.Bytes("kPw_NameOfEntrance", new byte[133]);
        return Enumerable.Range(0, ofEntrance.Length)
            .Where(e => Assets.GetAssetU8(Assets.kEntranceData_palace_idx, e) == dungeon * 2)
            .Select(e => Text(lines, ofEntrance[e])).Where(n => n != null)
            .GroupBy(n => n).OrderByDescending(g => g.Count()).FirstOrDefault()?.Key;
    }

    private static (int X, int Y, string Name)[] Of(int world)
    {
        ushort[] lines = VersionTables.Words("kPw_PlaceNames", new ushort[kLine]);
        var names = new List<(int X, int Y, string Name)>();
        for (int area = 0; area < 0x40; area++)
        {
            string name = Text(lines, world + area);
            if (name == null)
                continue;
            int size = Assets.GetAssetU8(Assets.kOverworldMapIsSmall_idx, area) == 0 ? 2 * kArea : kArea;
            int x = (area & 7) * kArea + size / 2, y = (area >> 3) * kArea + size / 2;
            if ((area & 7) != 0 && Text(lines, world + area - 1) == name)   // two areas of one place: once, in their middle
            {
                names.RemoveAll(n => n.X == x - kArea && Math.Abs(n.Y - y) < kLineHigh);
                x -= kArea / 2;
            }
            int cut = size == kArea && name.Length > kLetters ? name.LastIndexOf(' ') : -1;
            if (cut < 0)
                names.Add((x, y, name));
            else   // (too long for a small area: on two lines)
            {
                names.Add((x, y - kLineHigh / 2, name[..cut]));
                names.Add((x, y + kLineHigh / 2, name[(cut + 1)..]));
            }
        }
        return names.ToArray();
    }

    // The letters of its status display are where its graphics had room for them.
    private const string kLetterOf = "\u002dA\u0051B\u0052C\u0053D\u006cE\u006dF\u006eG\u006fH\u007cI\u0087K\u0088L\u0089M\u008bN\u008cO\u008fP\u009cQ\u00a7R\u00a9S\u00aaT\u00abU\u00acV\u00d7W\u00f7Y\u002eZ\u0030'\u003f-";

    private static string Text(ushort[] lines, int number)
    {
        var text = new System.Text.StringBuilder();
        for (int i = 0; i < kLine && number * kLine + i < lines.Length; i++)
        {
            int tile = lines[number * kLine + i] & 0x3ff, at = -1;
            for (int k = 0; k < kLetterOf.Length && at < 0; k += 2)
                if (kLetterOf[k] == tile)
                    at = k + 1;
            char c = at < 0 ? ' ' : kLetterOf[at];
            text.Append(char.IsLetter(c) && text.Length != 0 && (char.IsLetter(text[^1]) || text[^1] == '\'') ? char.ToLowerInvariant(c) : c);
        }
        string name = text.ToString().Trim();
        return name.Length >= 3 && name[0] != '\'' ? name : null;   // (a place it does not name: a mark only)
    }
}
