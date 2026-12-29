using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Triforge.RomData;

public static partial class GameDataBuilder
{
    private static void CompileChineseText(AssetFile assets, Rom rom, RomLayout L)
    {
        var tables = L.ChineseRom ?? throw new InvalidDataException("The Chinese ROM layout has no Chinese tables.");
        var ownText = L.OwnText ?? throw new InvalidDataException("The Chinese ROM layout has no own-text ranges.");
        var messages = new List<byte>();
        int end = ownText.MessagesEnd;
        int previous = 0;
        int terminators = 0;

        for (int i = 0; i < tables.MessagePointerCount; i++)
        {
            int pointer = rom.Get24(tables.MessagePointers + i * 3);
            if (pointer < ownText.Messages || pointer >= end || (pointer & 0x8000) == 0 || pointer <= previous)
                throw new InvalidDataException($"Invalid Chinese message pointer {i}: 0x{pointer:x6}.");
            previous = pointer;

            int address = pointer;
            bool terminated = false;
            for (int scanned = 0; scanned < 4096; scanned++)
            {
                byte value = rom.GetByte(address);
                int following = value == 0xFE ? rom.GetByte(NextRomAddress(address)) : 0;
                int length = ChineseCharacterLength(value, (byte)following);
                for (int j = 0; j < length; j++)
                {
                    messages.Add(rom.GetByte(address));
                    address = NextRomAddress(address);
                }
                if (value == 0xFB)
                {
                    terminators++;
                    terminated = true;
                    break;
                }
            }
            if (!terminated)
                throw new InvalidDataException($"Unterminated Chinese message {i}.");
        }

        if (terminators != tables.MessagePointerCount)
            throw new InvalidDataException($"Expected {tables.MessagePointerCount} Chinese messages; found {terminators}.");

        int[] missing = L.MissingMessages ?? Array.Empty<int>();
        var numbers = new List<byte>((terminators + missing.Length) * 2);
        int ownNumber = 0;
        for (int usNumber = 0; usNumber < terminators + missing.Length; usNumber++)
        {
            int number = missing.Contains(usNumber) ? 0xFFFF : ownNumber++;
            numbers.Add((byte)number);
            numbers.Add((byte)(number >> 8));
        }
        if (ownNumber != terminators)
            throw new InvalidDataException($"Mapped {ownNumber} Chinese messages; expected {terminators}.");

        assets.Packed("kDialogue", new[] { AssetFile.PackArrays(new[] { messages.ToArray(), numbers.ToArray() }) });
        assets.Packed("kDialogueFont", new[]
        {
            AssetFile.PackArrays(new[]
            {
                rom.GetBytes(ownText.FontGfx, ownText.FontGfxEnd - ownText.FontGfx),
                rom.GetBytes(ownText.FontMasks, ownText.FontMasksSize),
                rom.GetBytes(tables.SupplementaryFontFirst, tables.SupplementaryFontFirstLength),
                rom.GetBytes(tables.SupplementaryFontSecond, tables.SupplementaryFontSecondLength),
            }),
        });
        assets.Packed("kDialogueMap", new[]
        {
            AssetFile.PackArrays(new[] { Encoding.UTF8.GetBytes("zh"), new byte[] { 0, 0, 12 } }),
        });
    }

    private static int ChineseCharacterLength(byte value, byte following)
    {
        if (value == 0xFE)
            return following is >= 0x6B and <= 0x6E or >= 0x77 and <= 0x7A ? 3 : 2;
        return value >= 0x80 && (value < 0xD0 || value is 0xFC or 0xFD) ? 2 : 1;
    }

    private static int NextRomAddress(int address) =>
        (address & 0xFFFF) == 0xFFFF ? address + 0x8001 : address + 1;
}
