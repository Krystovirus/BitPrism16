using System;
using System.Linq;
using Triforge.Snes;
using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port (presentation): what the game does to its colors this frame, for the colors it does not hold - the mods'
/// pictures, a mod's look of Link, another area's background (the open world). A fade (the palette filter: going down a
/// hole, a door, a spell, the mirror's white) brings the colors shown (CGRAM, from main_palette_buffer) from those the
/// game wants (aux_palette_buffer) down to black or up to white, step by step, a channel's every level on its own way; a
/// mod may tint them. Each frame, the level shown for each level wanted is read from the colors the game holds, so the
/// others take the very same way: two areas meet at their border all through the fade. Null when the colors are shown as
/// wanted (nearly always).
/// </summary>
public static class PaletteFade
{
    // The colors the game fades together (a row's transparent color apart): the background's, the sprites', and Link's own
    // (Ppu.OfLink), which stay as they are in most of its fades.
    private static readonly int[] kBackground = Places(i => i < 0x80);
    private static readonly int[] kSprites = Places(i => i >= 0x80 && !Ppu.OfLink(i));
    private static readonly int[] kLink = Places(i => i >= 0x80 && Ppu.OfLink(i));

    private const int kWhite = 0x7fff;

    // The colors wanted when the game last asked for white alone (the mirror: all of aux_palette_buffer), those it goes to
    // white from. It keeps them nowhere else, and Link's stay white there until his gear is loaded again.
    private static readonly ushort[] s_before = new ushort[256];

    private static readonly ushort[] s_wanted = new ushort[256];
    private static readonly Ppu.ColorFade s_background = new(), s_sprites = new(), s_link = new();
    private static readonly int[] s_seen = new int[32 * 32];   // how many colors of a level (the row) are shown at another (the column)

    private static int[] Places(Func<int, bool> of) => Enumerable.Range(0x20, 0xe0).Where(i => (i & 15) != 0 && of(i)).ToArray();

    /// <summary>
    /// The game is about to ask for white alone (PaletteFilter_InitializeWhiteFilter), or a state was loaded, maybe one
    /// where it had: the colors wanted, and those shown where white is asked already.
    /// </summary>
    public static void KeepWanted()
    {
        for (int i = 0; i < 256; i++)
        {
            int wanted = aux_palette_buffer[i] & 0x7fff;
            s_before[i] = (ushort)(wanted != kWhite ? wanted : main_palette_buffer[i] & 0x7fff);
        }
    }

    /// <summary>The colors the game wants, by their place in the palette, as they were before the fade when it asks for
    /// white alone. As of this frame's drawing.</summary>
    public static ReadOnlySpan<ushort> Wanted => s_wanted;

    /// <summary>Before the PPU draws (ZeldaRtl's frame): this frame's fades given to it.</summary>
    public static void BeforeDraw(Ppu ppu)
    {
        ppu.bankFade = Read(ppu, kBackground, s_background);
        ppu.objFade = Read(ppu, kSprites, s_sprites);
        ppu.linkFade = Read(ppu, kLink, s_link);
        ppu.wantedColors = s_wanted;
        ppu.enhWhite = ppu.bankFade?.White ?? 0f;
    }

    // From Link's death to a fairy's help the game asks for a black background, though the land around him is still shown as
    // the circle closes: the colors it wanted are those it put aside for his return (Death_Func1, GameOver_RiseALittle).
    private static bool PutAside => main_module_index == 0x12 && submodule_index is >= 2 and <= 12;

    private static Ppu.ColorFade Read(Ppu ppu, int[] places, Ppu.ColorFade fade)
    {
        bool aside = PutAside;
        bool white = Array.TrueForAll(places, i => (aux_palette_buffer[i] & 0x7fff) == kWhite);
        int changed = 0, held = 0;
        foreach (int i in places)
        {
            int shown = ppu.cgram[i] & 0x7fff, wanted = (aside && i < 0x80 ? Get_mapbak_palette(i) : aux_palette_buffer[i]) & 0x7fff;
            if (wanted == kWhite && (white || Ppu.OfLink(i) && shown != kWhite))
                wanted = s_before[i];
            s_wanted[i] = (ushort)wanted;
            if (shown != wanted)
                changed++;
            else if (wanted != 0 && wanted != kWhite)   // (a black does not darken, a white does not lighten)
                held++;
        }
        if (changed <= held)
            return null;   // nothing, or a few colors on their own (a crystal, a boss's glow)
        for (int channel = 0; channel < 3; channel++)
        {
            Array.Clear(s_seen);
            foreach (int i in places)
                s_seen[(s_wanted[i] >> channel * 5 & 31) * 32 + (ppu.cgram[i] >> channel * 5 & 31)]++;
            ReadChannel(fade.Levels[channel]);
        }
        return fade;
    }

    // The level shown for each of a channel's 32 levels: for one some colors have, the middle one of theirs, those that
    // would go under a lower level's brought together with it; for the others, between the nearest ones known.
    private static void ReadChannel(byte[] levels)
    {
        Span<(int First, int Last, float Shown, int Colors)> known = stackalloc (int, int, float, int)[32];
        int n = 0;
        for (int level = 0; level < 32; level++)
        {
            var row = s_seen.AsSpan(level * 32, 32);
            int colors = 0, middle = 0;
            foreach (int c in row)
                colors += c;
            if (colors == 0)
                continue;
            for (int under = row[0]; under * 2 < colors; under += row[middle])
                middle++;
            known[n++] = (level, level, middle, colors);
            for (; n > 1 && known[n - 2].Shown > known[n - 1].Shown; n--)
            {
                var (a, b) = (known[n - 2], known[n - 1]);
                known[n - 2] = (a.First, b.Last, (a.Shown * a.Colors + b.Shown * b.Colors) / (a.Colors + b.Colors), a.Colors + b.Colors);
            }
        }
        for (int level = 0, next = 0; level < 32; level++)
        {
            while (next < n && known[next].Last < level)
                next++;
            float shown;
            if (next == n)
                shown = Past(known[n - 1].Last, known[n - 1].Shown, level);
            else if (known[next].First <= level)
                shown = known[next].Shown;
            else if (next == 0)
                shown = Past(known[0].First, known[0].Shown, level);
            else
            {
                var (a, b) = (known[next - 1], known[next]);
                shown = a.Shown + (b.Shown - a.Shown) * (level - a.Last) / (b.First - a.Last);
            }
            levels[level] = (byte)Math.Clamp((int)MathF.Round(shown), 0, 31);
        }
    }

    // A level under or over all those known: lighter by as much as the nearest one, or darker in the same proportion.
    private static float Past(int known, float shown, int level) =>
        shown >= known ? shown + level - known : shown * level / known;
}
