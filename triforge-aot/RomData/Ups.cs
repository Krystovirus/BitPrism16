using System;
using System.IO;

namespace Triforge.RomData;

/// <summary>
/// A UPS patch: the other kind of file a hack is given as (Parallel Worlds' authors give theirs so). "UPS1", the length of
/// the file it is for and of the one it makes, then pieces (how many bytes stay as they are, then the bytes to combine
/// with the file's by XOR, a 0 last), then three checksums of 4 bytes, not looked at here: the ROM made is known by its
/// SHA-1. Its numbers: 7 bits a byte, the smallest first, the last with its high bit set.
/// </summary>
public static class Ups
{
    private const int kChecksums = 12;

    /// <summary>The file is a UPS patch ("UPS1" at its start).</summary>
    public static bool Is(ReadOnlySpan<byte> file) => file.StartsWith("UPS1"u8);

    public static byte[] Apply(byte[] rom, byte[] patch)
    {
        if (!Is(patch))
            throw new InvalidDataException("This is not a UPS patch.");
        int p = 4, end = patch.Length - kChecksums;
        byte Next() => p < end ? patch[p++] : throw new InvalidDataException("The UPS patch ends too early.");
        long Number()
        {
            long v = 0;
            for (int shift = 0; shift < 35; shift += 7)
            {
                byte b = Next();
                v += (long)(b & 0x7f) << shift;
                if ((b & 0x80) != 0)
                    return v;
                v += 1L << shift + 7;
            }
            throw new InvalidDataException("The UPS patch is damaged.");
        }
        if (Number() != rom.Length)
            throw new InvalidDataException("This UPS patch is for another file.");
        long length = Number();
        if (length > Ips.LongestRom)
            throw new InvalidDataException("This UPS patch makes a file too long to be a ROM.");
        byte[] r = new byte[length];
        rom.AsSpan(0, (int)Math.Min(rom.Length, length)).CopyTo(r);
        for (long at = 0; p < end; at++)
        {
            at += Number();
            for (byte b; (b = Next()) != 0; at++)
                if (at < length)
                    r[at] ^= b;
        }
        return r;
    }
}
