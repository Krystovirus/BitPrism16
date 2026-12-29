using System.Linq;

namespace Triforge.RomData;

public sealed partial class RomLayout
{
    private static RomLayout s_chineseJapanese;

    /// <summary>The simplified Chinese ROM based on Japan 1.0.</summary>
    public static RomLayout ChineseJapanese => s_chineseJapanese ??= Jp.AsChineseJapanese();

    /// <summary>Chinese-only ROM data used by its dialogue compiler and ROM UI integration.</summary>
    internal ChineseRomTables ChineseRom { get; private set; }

    internal sealed class ChineseRomTables
    {
        internal int MessagePointers;
        internal int MessagePointerCount;
        internal int KeyboardPagesFirstBase;
        internal int KeyboardPagesSecondBase;
        internal int KeyboardPagesFirstCount;
        internal int KeyboardPageCount;
        internal int KeyboardPageSize;
        internal int KeyCodeTable;
        internal int KeyCodeEntriesPerPage;
        internal int SupplementaryFontFirst;
        internal int SupplementaryFontFirstLength;
        internal int SupplementaryFontSecond;
        internal int SupplementaryFontSecondLength;
        internal int FileSelectFont;
        internal int FileSelectFontLength;

        internal int KeyboardPageAddress(int page)
        {
            if ((uint)page >= (uint)KeyboardPageCount)
                throw new System.ArgumentOutOfRangeException(nameof(page));
            return page < KeyboardPagesFirstCount
                ? KeyboardPagesFirstBase + page * KeyboardPageSize
                : KeyboardPagesSecondBase + (page - KeyboardPagesFirstCount) * KeyboardPageSize;
        }
    }

    private RomLayout AsChineseJapanese()
    {
        var L = (RomLayout)MemberwiseClone();
        L.OwnText = new OwnTextTables
        {
            Messages = 0x228000,
            MessagesEnd = 0x238154,
            FontGfx = 0x8E8000,
            FontGfxEnd = 0x8EB844,
            FontMasks = 0x8EB844,
            FontMasksSize = 0x0A00,
        };
        L.NameFileRom = 0x8CD7DF;
        L.NameFileRomLength = 0x039C;
        L.ChineseRom = new ChineseRomTables
        {
            MessagePointers = 0x218000,
            MessagePointerCount = 395,
            KeyboardPagesFirstBase = 0x288000,
            KeyboardPagesSecondBase = 0x298000,
            KeyboardPagesFirstCount = 7,
            KeyboardPageCount = 9,
            KeyboardPageSize = 0x1200,
            KeyCodeTable = 0x2A8000,
            KeyCodeEntriesPerPage = 72,
            SupplementaryFontFirst = 0x308000,
            SupplementaryFontFirstLength = 0x18000,
            SupplementaryFontSecond = 0x338000,
            SupplementaryFontSecondLength = 0x8000,
            FileSelectFont = 0x3E8000,
            FileSelectFontLength = 1408,
        };
        // The Chinese ROM stores its translated EQUIPMENT/DUNGEON HUD words at the Japan 1.0 code-table address.
        // The Japan layout does not need an override because its values match the game's fallback table.
        L.CodeTables = (L.CodeTables ?? System.Array.Empty<Raw>())
            .Concat(new[]
            {
                new Raw("kProgressIconPendantsBg", true, 0x8DE860, 90),
                new Raw("kProgressIconCrystalsBg", true, 0x8DE914, 90),
                new Raw("kHudEquipmentDungeonItemText", true, 0x8DED09, 16),
            })
            .ToArray();
        // The ROM's HUD tilemap supplies these headings; don't overwrite them with the USA code's ITEM/DO tiles.
        L.CodeConstants = (L.CodeConstants ?? System.Array.Empty<(string Name, byte[] Data)>())
            .Concat(new[]
            {
                ("kHudItemLabel", new byte[] { 0xc8, 0x25, 0xc9, 0x25 }),
                ("kHudDoLabel", new byte[] { 0xca, 0x25, 0xcb, 0x25 }),
            })
            .ToArray();
        return L;
    }
}
