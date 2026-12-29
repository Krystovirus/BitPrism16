using System;
using System.IO;

namespace Triforge.RomData;

/// <summary>
/// An IPS patch: how a hack of the game is given (the player's own ROM, the patch beside it). "PATCH", then records
/// (where: 3 bytes, how many: 2, high byte first, then the bytes; a count of 0: a run, its length 2 bytes and its
/// byte), then "EOF" (and maybe the length the file is cut to).
/// </summary>
public static class Ips
{
    /// <summary>The file is an IPS patch ("PATCH" at its start).</summary>
    public static bool Is(ReadOnlySpan<byte> file) => file.StartsWith("PATCH"u8);

    public static byte[] Apply(byte[] rom, byte[] patch)
    {
        if (patch.Length < 8 || !Is(patch))
            throw new InvalidDataException("This is not an IPS patch.");
        // the records are gone through twice: how long the ROM becomes, then what they write
        int length = rom.Length;
        Walk(patch, (at, count, _, _) => length = Math.Max(length, at + count));
        if (length > LongestRom)
            throw new InvalidDataException("This IPS patch makes a file too long to be a ROM.");
        byte[] r = new byte[length];
        rom.CopyTo(r, 0);
        int cut = Walk(patch, (at, count, from, fill) =>
        {
            if (from < 0)
                r.AsSpan(at, count).Fill(fill);
            else
                patch.AsSpan(from, count).CopyTo(r.AsSpan(at));
        });
        if (cut >= 0 && cut < length)
            Array.Resize(ref r, cut);
        return r;
    }

    /// <summary>The largest ROM a patch may make: 8 MB, the SNES's largest.</summary>
    internal const int LongestRom = 0x800000;

    // Each record in turn: where it writes, how many bytes, where they are in the patch (-1: a run of the last one). Gives
    // the length the file is cut to, or -1.
    private static int Walk(byte[] patch, Action<int, int, int, byte> record)
    {
        int p = 5;
        int Next(int n)
        {
            if (p + n > patch.Length)
                throw new InvalidDataException("The IPS patch ends too early.");
            int v = 0;
            for (; n > 0; n--)
                v = v << 8 | patch[p++];
            return v;
        }
        while (true)
        {
            int at = Next(3);
            if (at == 0x454f46)   // "EOF"
                break;
            int count = Next(2);
            if (count == 0)
            {
                count = Next(2);
                record(at, count, -1, (byte)Next(1));
                continue;
            }
            if (p + count > patch.Length)
                throw new InvalidDataException("The IPS patch ends too early.");
            record(at, count, p, 0);
            p += count;
        }
        return patch.Length - p == 3 ? Next(3) : -1;
    }
}
