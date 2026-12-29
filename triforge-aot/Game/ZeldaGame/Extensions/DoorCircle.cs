using System;
using Triforge.Snes;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port (wide picture): the round window that closes on Link at a door and opens around him past it. The game keeps its edges in
/// 8 bits, the console's 256 columns: a wider picture had it cut straight there, and its sides black until the end. Here its
/// edges on each line of the picture, whatever its size. Near Link it has the game's own size; farther it grows faster, to
/// have reached the picture's sides when the game's own is at its largest. The picture only: the game's tables are never touched.
/// </summary>
internal static class DoorCircle
{
    private const int kNear = 35, kLargest = 126;   // the game's own sizes: up to the first as it is; the last one (kSpotlight_goal)

    private static int s_x, s_y, s_size, s_stamp = -1;
    private static bool s_isAllOpen;
    private static double s_high;   // half its height in this picture (it is twice as wide)

    /// <summary>The game made its table for this frame: where the window's middle is on the console's screen, and its size.</summary>
    public static void Note(int x, int y, int size)
    {
        (s_x, s_y, s_size, s_isAllOpen) = (x, y, size, false);
        s_stamp = ZeldaRtl.Env.ppu?.oamStamp ?? -1;
    }

    /// <summary>The game's table is open on every line, from edge to edge.</summary>
    public static void NoteOpen()
    {
        s_isAllOpen = true;
        s_stamp = ZeldaRtl.Env.ppu?.oamStamp ?? -1;
    }

    /// <summary>A picture begins: whether it has that window, and shows more than the console's screen.</summary>
    public static bool Begin(Ppu ppu)
    {
        if (!GameHost.PortAdditions || s_stamp != ppu.oamStamp || ppu.extraLeftCur == 0 && ppu.extraRightCur == 0 && !ppu.Grown)
            return false;
        int left = ppu.viewShiftX - ppu.extraLeftCur, right = ppu.viewShiftX + 256 + ppu.extraRightCur;
        int top = -ppu.viewShiftY, bottom = top + 224 + ppu.extraBottomMax;
        double across = Math.Max(s_x - left, right - s_x) / 2.0, down = Math.Max(s_y - top, bottom - s_y);
        double most = Math.Max(kLargest, Math.Max(across, Math.Min(down, across)) + 2);
        s_high = s_size <= kNear ? s_size : kNear + (s_size - kNear) * (most - kNear) / (kLargest - kNear);
        return true;
    }

    /// <summary>Its edges on a row of the console's screen (0 the first one; there are some above and below in a larger
    /// picture), the last column included; the first past the last: nothing shows there.</summary>
    public static (int Left, int Right) EdgesAt(int row)
    {
        if (s_isAllOpen)
            return (short.MinValue, short.MaxValue);
        double far = row - s_y;
        if (s_high <= 0 || Math.Abs(far) >= s_high)
            return (1, 0);
        int half = (int)(2 * Math.Sqrt(s_high * s_high - far * far));
        return (s_x - half, s_x + half);
    }
}
