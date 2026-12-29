using System;

namespace Triforge.ZeldaGame;

public static partial class SelectFile
{
    /// <summary>The Chinese ROM's default Link name in its four-word file-name field.</summary>
    internal static void WriteChineseLinkName(byte[] sram, int slotOffset)
    {
        ushort[] name = { 0x8241, 0x806c, 0x0188, 0x0188 };
        for (int i = 0; i < name.Length; i++)
            BitConverter.TryWriteBytes(sram.AsSpan(slotOffset + 0x3d9 + i * 2), name[i]);
    }
}
