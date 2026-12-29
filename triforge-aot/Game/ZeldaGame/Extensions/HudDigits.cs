using Triforge.Snes;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port: the counters' digits as the player may ask for them (the options' Large counter numbers): as wide as the game's,
/// half as tall again, with a dark line around. Drawn by the HUD's pieces (<see cref="HudView"/>), in the game's own colors.
/// </summary>
internal static class HudDigits
{
    internal const int First = 0x90, Width = 8, Height = 13;   // (with the line)

    // six pixels by eleven, the line around them left out
    private static readonly string[] s_ink =
    {
        ".####. ##..## ##..## ##..## ##..## ##..## ##..## ##..## ##..## ##..## .####.",
        "..##.. .###.. ####.. ..##.. ..##.. ..##.. ..##.. ..##.. ..##.. ..##.. ######",
        ".####. ##..## ##..## ....## ....## ...##. ..##.. .##... ##.... ##.... ######",
        ".####. ##..## ##..## ....## ....## ..###. ....## ....## ##..## ##..## .####.",
        "...##. ...##. ..###. ..###. .#.##. .#.##. ##.##. ###### ###### ...##. ...##.",
        "###### ##.... ##.... ##.... #####. ##..## ....## ....## ##..## ##..## .####.",
        ".####. ##..## ##..## ##.... #####. ##..## ##..## ##..## ##..## ##..## .####.",
        "###### ###### ....## ....## ...##. ...##. ..##.. ..##.. ..##.. .##... .##...",
        ".####. ##..## ##..## ##..## .####. ##..## ##..## ##..## ##..## ##..## .####.",
        ".####. ##..## ##..## ##..## ##..## ##..## .##### ....## ##..## ##..## .####.",
    };

    // 1: the ink, 2: the line
    private static readonly byte[][] s_cells = Cells();

    private static byte[][] Cells()
    {
        var cells = new byte[s_ink.Length][];
        for (int n = 0; n < cells.Length; n++)
        {
            string[] rows = s_ink[n].Split(' ');
            bool Ink(int x, int y) => (uint)(x - 1) < 6 && (uint)(y - 1) < (uint)rows.Length && rows[y - 1][x - 1] == '#';
            cells[n] = new byte[Width * Height];
            for (int y = 0; y < Height; y++)
                for (int x = 0; x < Width; x++)
                {
                    bool line = false;
                    for (int d = 0; d < 9; d++)
                        line |= Ink(x + d % 3 - 1, y + d / 3 - 1);
                    cells[n][y * Width + x] = (byte)(Ink(x, y) ? 1 : line ? 2 : 0);
                }
        }
        return cells;
    }

    /// <summary>That tile of the HUD is a digit.</summary>
    internal static bool Is(ushort tile) => (tile & 0x3ff) is >= First and < First + 10;

    /// <summary>A digit in a piece's picture, in the lightest and the darkest of the colors the game draws it with;
    /// <paramref name="filled"/>: the line's color all over its place, not around it only (a digit in a box).</summary>
    internal static void Draw(Ppu.ExtImage image, int x, int y, ushort tile, System.ReadOnlySpan<ushort> colors, bool filled = false)
    {
        static int Light(int c) => (c & 31) * 2 + (c >> 5 & 31) * 4 + (c >> 10 & 31);
        ushort ink = colors[0], line = colors[0];
        foreach (ushort c in colors)
        {
            if (Light(c) > Light(ink)) ink = c;
            if (Light(c) < Light(line)) line = c;
        }
        var cell = s_cells[(tile & 0x3ff) - First];
        for (int i = 0; i < cell.Length; i++)
            if (cell[i] != 0 || filled)
                image.Pixels[(y + i / Width) * image.Width + x + i % Width] = (ushort)((cell[i] == 1 ? ink : line) | 0x8000);
    }
}
