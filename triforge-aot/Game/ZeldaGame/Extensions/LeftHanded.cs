using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port (option "Left-handed Link", Features.kFeatures0_LeftHanded): Link keeps his sword in his left hand and his shield on
/// his right arm whichever way he faces. The game draws him facing right as the mirror image of him facing left, which puts
/// the sword in his right hand there. With the option, facing right with the sword or an item out: it and the hand that holds it
/// are on his far side, his shield is on the arm towards the player (the picture it has when he faces down), the swing goes
/// from above him to straight ahead and stops there, and the shield covers what comes from below instead of above.
/// All of it is made of the game's own pictures (or those of the player's Link), put elsewhere; only the arm that carries the
/// shield is drawn here, over them. Off, nothing differs.
/// </summary>
public static class LeftHanded
{
    public static bool On => (Features.enhanced_features0 & Features.kFeatures0_LeftHanded) != 0;

    private const int kRight = 6;

    // The swing's steps facing right (button_b_frames 0-8), from the game's: from above him to straight ahead, where it stops
    // (the game's goes on below him, across his body: the way of a right hand).
    private static readonly byte[] kSwing = { 0, 1, 2, 3, 4, 5, 5, 5, 5 };

    /// <summary>The step of the game's swing to draw and strike with at that one (the same but for the swing facing right).</summary>
    public static int Swing(int step) => On && link_direction_facing == kRight && (uint)step < (uint)kSwing.Length ? kSwing[step] : step;

    /// <summary>
    /// He faces right in a pose that has something in his left hand (<see cref="PlayerOam"/>'s rows): the sword held out (2),
    /// against a wall (3) and in the swing (39), drawn back for the spin (15, its last two steps; the spin itself is left-handed
    /// in the game already), the rods and the hammer (6), the powder (8), the boomerang (9), the hookshot (32), the canes (34).
    /// Not the shovel nor the bug net, held in both hands, nor the bow, which he aims with his right arm (<see cref="Behind"/>).
    /// </summary>
    public static bool Shows(int row, int step = 0) => On && link_direction_facing == kRight &&
        (row is 2 or 3 or 6 or 8 or 9 or 32 or 34 or 39 || row == 15 && step >= 14);

    /// <summary>What he holds is behind his body in the picture: in those poses, with the bow (7), and with the bug net where
    /// its turn has him face right (35).</summary>
    public static bool Behind(int row, int step) => Shows(row, step) || On && link_direction_facing == kRight &&
        (row == 7 || row == 35 && step is 0 or 1);

    /// <summary>
    /// The picture of his body in that pose. The game's have the arm that strikes painted across his chest, the near one: he has
    /// his standing picture instead (his walking one where he lunges or steps), so that only what reaches past him shows.
    /// </summary>
    public static int Body(int row, int step) => row switch
    {
        2 => (step % 3) switch { 0 => kStanding, 1 => kStepBack, _ => kStepForward },
        39 => step < 3 ? kStanding : kStepForward,
        6 or 34 => step < 2 ? kStanding : kStepForward,
        8 => step < 4 ? kStanding : kStepForward,
        9 => step < 1 ? kStanding : kStepForward,
        3 or 32 => kStepForward,
        _ => kStanding,
    };

    // His pictures facing right (PlayerOam.kLinkDmaGraphicsIndices): standing, and two of his walk's.
    private const int kStanding = 13, kStepBack = 198, kStepForward = 202;

    /// <summary>He stands or walks to the right (0; 10 in grass or shallow water) with his shield before him: the game's
    /// pictures have it in his far hand, the left. It stays where it is, on his near arm.</summary>
    public static bool Carries(int row) => On && link_direction_facing == kRight && (row is 0 or 10) && link_shield_type != 0;

    /// <summary>
    /// The picture of his body then, from the game's (<paramref name="picture"/>). Its near arm, which hangs down or swings, is
    /// drawn anew as the frame's tiles are copied (<see cref="Redraw"/>), in the colors of the player's Link. One who is built
    /// too differently from the game's for that arm (<see cref="Paint"/>), or in true colors, has those of his own pictures
    /// whose near arm is before him.
    /// </summary>
    public static int CarryingBody(int row, int step, int picture)
    {
        int arm = LinkTrueColor.Tiles != null ? -1 : System.Array.FindIndex(s_arms, a => a.Picture == picture);
        if (arm >= 0 && Painted() is { } painted)
        {
            s_redrawn = painted[arm];
            s_redrawnPicture = picture;
            return picture;
        }
        return (row == 0 ? kWalk : kWade) is var p && (uint)step < (uint)p.Length ? p[step] : p[0];
    }

    private static readonly byte[] kWalk = { 45, 45, 196, 197, 198, 45, 46, 47, 46 };
    private static readonly byte[] kWade = { 45, 46, 47, 45, 46, 47 };

    // The near arm held out to the shield, in each picture of his walk to the right: the pixels to change in the lower half of
    // him (16 x 16), from the row First on. '.' stays, 0 to e: the color of his palette (0 none, 5 outline, 9 a tunic, 2 its hem,
    // e sleeve, d hand), for the Link of the game; another's own colors take their place. Sum: of the game's tiles they are meant for.
    private sealed record Arm(int Picture, uint Sum, int First, params string[] Rows);
    private static readonly Arm[] s_arms =
    {
        new(13, 0x23948b77, 3, ".............0..", "............050.", "...........5.50.", "......a.eeeedd5.", "......a5.eee..5.", ".....9955.599...", "......299999....", "......92222.....", ".......999......"),
        new(196, 0x87bb7d6a, 2, ".............0..", "............050.", "...........5.50.", ".......5eeeedd5.", "..........ee5.5.", ".......a5.559...", "........9999....", ".........999...."),
        new(197, 0x0317a8ba, 3, ".............00.", ".............50.", "..........eedd5.", "...........e55..", ".......a955.99..", ".........9999..."),
        new(198, 0x2ad5ed12, 3, "..............0.", "...........5..0.", ".......999......", "...........e....", ".........e....5."),
        new(199, 0x29daafa2, 3, ".............0..", "............050.", ".......99995.50.", "......95.eeedd5.", "......95.eee5...", "......9...5.....", "......2999......", "......9992......"),
        new(200, 0x3b99cf75, 2, ".............0..", "............050.", "...........5.50.", "......a5eeeedd..", "......a5.eee5.5.", ".....aa9.5559...", ".....aaaa.9.....", ".....9aaa......."),
        new(201, 0x9e00d288, 3, ".............0..", ".....999999..50.", "....9a95eeeedd5.", "....aa9.eeee55..", "....9aa9555.....", "......9........."),
        new(202, 0xca6e811c, 3, ".............0..", "............000.", "....9999.99..50.", "....aa9.eeeedd5.", "...9aa95eeee.5..", "...92aa.555....."),
        new(214, 0xf2727899, 4, ".............0..", "............050.", "...........5.50.", "......a.eeeedd5.", "......a5..ee5.5.", ".....9..55.9.95.", "........99999...", ".........229...."),
        new(215, 0x40fa268c, 5, ".............0..", "............050.", ".........955.50.", "......95e.eedd5.", ".......5e..e55..", "........5.5.95..", "..........999..."),
    };

    private static byte[] s_redrawn;
    private static int s_redrawnPicture;

    /// <summary>Link is about to be drawn: no picture of him to redraw yet.</summary>
    public static void Begin() => s_redrawn = null;

    /// <summary>Link's tiles were just copied to VRAM (Nmi.NMI_DoUpdates): his near arm is put before him in them.</summary>
    public static void Redraw(ushort[] vram)
    {
        if (s_redrawn is not { } tiles || link_dma_graphics_index >> 1 != s_redrawnPicture)
            return;
        for (int i = 0; i < 0x20; i++)
        {
            vram[0x4020 + i] = (ushort)(tiles[i * 2] | tiles[i * 2 + 1] << 8);
            vram[0x4120 + i] = (ushort)(tiles[0x40 + i * 2] | tiles[0x41 + i * 2] << 8);
        }
    }

    // The place of a picture's lower half in Link's sheet: two tiles, and two more 0x200 bytes on.
    private static int Source(Arm arm) => Misc.kLinkDmaSources2[arm.Picture] - 0x8000;

    // The arm he strikes with to the right, in the sheet (Misc.kLinkDmaSources3): its sleeve and hand give him their colors.
    private const int kStrikingArm = 0xe780 - 0x8000;

    private const int kOutline = 5;
    // How much of his body has to be where the game's Link has it (outline, inside or nothing, by pixel), in hundredths.
    private const int kAlike = 75;

    private static uint s_paintedOf;
    private static byte[][] s_painted;

    // The pictures of s_arms with the arm, for the Link of now; null: not for him. Made again when his sheet changes.
    private static byte[][] Painted()
    {
        byte[] sheet = Assets.kLinkGraphics;
        uint sum = Sum(sheet, kStrikingArm, 2166136261);
        foreach (var arm in s_arms)
            sum = Sum(sheet, Source(arm), sum);
        if (sum != s_paintedOf)
        {
            s_painted = Paint(sheet);
            s_paintedOf = sum;
        }
        return s_painted;
    }

    private static uint Sum(byte[] sheet, int at, uint sum)
    {
        for (int i = 0; i < 0x80; i++)
            sum = (sum ^ sheet[at + (i < 0x40 ? i : 0x1c0 + i)]) * 16777619;
        return sum;
    }

    private static byte[][] Paint(byte[] sheet)
    {
        // The game's own Link, from the player's ROM, whatever Link he plays with.
        var games = new byte[0x7000];
        System.Array.Copy(Assets.g_asset_ptrs[Assets.kLinkGraphics_idx], (int)Assets.g_asset_offsets[Assets.kLinkGraphics_idx], games, 0, games.Length);
        var game = new int[s_arms.Length][,];
        var his = new int[s_arms.Length][,];
        int alike = 0;
        for (int n = 0; n < s_arms.Length; n++)
        {
            if (Sum(games, Source(s_arms[n]), 2166136261) != s_arms[n].Sum)
                return null;   // a hack's ROM, with another Link
            game[n] = Pixels(games, Source(s_arms[n]));
            his[n] = Pixels(sheet, Source(s_arms[n]));
            for (int y = 3; y < 13; y++)
                for (int x = 0; x < 16; x++)
                    if (Kind(game[n][y, x]) == Kind(his[n][y, x]))
                        alike++;
        }
        if (alike * 100 < kAlike * s_arms.Length * 160)
            return null;
        var striking = Pixels(sheet, kStrikingArm);
        int sleeve = striking[3, 1] != 0 ? striking[3, 1] : kOutline, hand = striking[4, 5] != 0 ? striking[4, 5] : kOutline;
        // His clothes: the color he has most often where the game's Link has that one (not the nearest: a button would spread).
        var count = new int[16, 16];
        for (int n = 0; n < s_arms.Length; n++)
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++)
                    count[game[n][y, x], his[n][y, x]]++;
        var clothes = new int[16];
        for (int color = 0; color < 16; color++)
        {
            clothes[color] = color;
            for (int c = 1, most = 0; c < 16; c++)
                if (c != kOutline && count[color, c] > most)
                    (clothes[color], most) = (c, count[color, c]);
        }
        var painted = new byte[s_arms.Length][];
        for (int n = 0; n < painted.Length; n++)
            painted[n] = Paint(s_arms[n], game[n], his[n], sleeve, hand, clothes);
        return painted;

        static int Kind(int color) => color == 0 ? 0 : color == kOutline ? 1 : 2;
    }

    private static byte[] Paint(Arm arm, int[,] game, int[,] his, int sleeve, int hand, int[] clothes)
    {
        var tiles = new byte[0x80];
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++)
            {
                char c = (uint)(y - arm.First) < (uint)arm.Rows.Length ? arm.Rows[y - arm.First][x] : '.';
                int wanted = c == '.' ? game[y, x] : c <= '9' ? c - '0' : c - 'a' + 10;
                int color = wanted == 14 ? sleeve : wanted == 13 ? hand : c == '.' ? his[y, x]
                    : wanted is 0 or kOutline ? wanted : clothes[wanted];
                int at = (y < 8 ? 0 : 0x40) + (x >> 3) * 32 + (y & 7) * 2;
                for (int bit = 0; bit < 4; bit++)
                    if ((color >> bit & 1) != 0)
                        tiles[at + (bit >> 1) * 16 + (bit & 1)] |= (byte)(0x80 >> (x & 7));
            }
        return tiles;
    }

    // 16 x 16 pixels of a sheet: two tiles, and two more 0x200 bytes on (4 bits a pixel).
    private static int[,] Pixels(byte[] sheet, int at)
    {
        var pixels = new int[16, 16];
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++)
            {
                int o = at + (y < 8 ? 0 : 0x200) + (x >> 3) * 32 + (y & 7) * 2, bit = 7 - (x & 7);
                pixels[y, x] = sheet[o] >> bit & 1 | (sheet[o + 1] >> bit & 1) << 1 | (sheet[o + 16] >> bit & 1) << 2 | (sheet[o + 17] >> bit & 1) << 3;
            }
        return pixels;
    }

    /// <summary>The order his pieces are drawn in then: the shield, his body, the sword (as when he faces up).</summary>
    public const int kOrder = 3;

    /// <summary>His left hand is the far one: higher in the picture.</summary>
    public const int kHandUp = 3;

    /// <summary>How much higher his hand is in that pose: not with the hookshot, whose handle stays level with its chain.</summary>
    public static int HandUp(int row) => row == 32 ? 0 : kHandUp;

    /// <summary>The shield's place on him, from his body's.</summary>
    public const int kShieldX = -1, kShieldY = 8;
}
