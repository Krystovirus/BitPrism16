using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
namespace Triforge.ZeldaGame;

// ROM-backed Chinese name and file-select UI. The ROM is read beside the
// versioned asset file and is never copied or modified here.
internal static class ChineseRomUi
{
    private const string SupportedSha1 = "223FBCE950367D14D488C27EC06BA6ECBC232FBC";
    private const int FileMap = 0x6000;
    private const int Font = 0x7000;
    private static byte[] rom;
    private static ushort[] inventoryFontBefore;
    private static bool inventoryFontLoaded;
    private static int inventoryDescription;
    private static int uploadedDescription;
    private const int KeyboardPages = 9;
    private const int PageGlyphs = 72;
    private const int Blank = 0x188;
    private const int NameOffset = 0x3d9;
    private const int SlotSize = 0x500;
    private const int LatinTiles = 0x120;
    private const int LabelTiles = 0x18c;
    private static int page;
    private static int keysX;
    private static int keysY;
    private static int nameLength;
    private static ushort[] name;
    private static byte[] beforeName;
    private static ushort[] beforeNameFont;
    private static int[] glyphSources;
    // Keyboard and label glyphs use a subset rasterized from Noto Sans CJK SC.
    // Verified source TTC SHA-256: 39FB47C543DA50618AB99E8B9E5529E54566BDBEF41719308165975F627D5C93.
    // See OFL-NotoSansCJK.txt for attribution; the full SIL OFL 1.1 is in src/Triforge/Content/Fonts/OFL-Noto.txt.
    // Chinese game glyphs are read from the hash-verified user ROM at runtime.
    private static byte[] latinTiles;
    private static byte[] labelTiles;
    private static readonly int[,] actionNameVram = { { -1, -1 }, { -1, -1 }, { -1, -1 } };
    private const string LatinNames = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    private const string LabelNames = "输入姓名确认删除翻页返回选字";

    public static void Load(string assetsFile, string language, Dictionary<string, byte[]> tables)
    {
        rom = null;
        name = null;
        for (int slot = 0; slot < 3; slot++)
            actionNameVram[slot, 0] = actionNameVram[slot, 1] = -1;
        inventoryFontLoaded = false;
        inventoryFontBefore = null;
        inventoryDescription = uploadedDescription = 0;
        if (language != "zh")
            return;
        string file = Path.Combine(Path.GetDirectoryName(assetsFile) ?? "", "rom.sfc");
        if (!File.Exists(file))
            return;
        byte[] candidate = File.ReadAllBytes(file);
        if (candidate.Length != 0x200000 || Convert.ToHexString(SHA1.HashData(candidate)) != SupportedSha1)
            return;
        rom = candidate;
        glyphSources = new int[2048];
        for (int p = 0; p < KeyboardPages; p++)
            for (int cell = 0; cell < PageGlyphs; cell++)
            {
                int code = KeyCode(p, cell);
                if (code > 0 && code < glyphSources.Length && glyphSources[code] == 0)
                    glyphSources[code] = PageOffset(p) + cell * 64;
            }
        latinTiles ??= Convert.FromHexString("000000000000001800380028002c0064007c004600c60082000000000000000000000000000000f8008c0084008c00f800840084008400f80000000000000000000000000000001c0062004000400040004000400062001c000000000000000000000000000000f8008c00840086008600860084008c00f80000000000000000000000000000007c004000400040007c004000400040007e0000000000000000000000000000007c004000400040007c00400040004000400000000000000000000000000000001e006200400040004f004300630023001e0000000000000000000000000000008600860086008600fe0086008600860086000000000000000000000000000000100010001000100010001000100010001000000000000000000000000000000004000400040004000400040004002400380000000000000000000000000000008c0088009000f000f000d80088008c0086000000000000000000000000000000400040004000400040004000400040007c000000000000000000000000000000c300c300e700a700af00bb009b009b0083000000000000000000000000000000c600c600e600a60096009e008e008e00860000000000000000000000000000003c0062004300410041004100430062003c0000000000000000000000000000007c004600420046007c0040004000400040000000000000000000000000003c0062004300410041004100430062003e000c000700000000000000000000000000f8008c0084008c00f800980088008c00840000000000000000000000000000003c0064004000700038000e00060046007c000000000000000000000000000000fe00100010001000100010001000100010000000000000000000000000000000860086008600860086008600c4004c00780000000000000000000000000000008600c600440044006c0028002800380030000000000000000000000000000000d900d9005d005700560066006600220022000000000000000000000000000000c4006c00280038003000380068004c00c600000000000000000000000000000062002600240014001800180018001800180000000000000000000000000000007e0004000c0018001000300020004000fe00000000000000000000000000000038004c0044004400c400440044004c0038000000000000000000000000000000300010001000100010001000100010007c00000000000000000000000000000078004c000c000c000800180030006000fc0000000000000000000000000000003c002600060004001c000600020066003c00000000000000000000000000000018001800380028004800c800fc000800080000000000000000000000000000007c004000400078004c0004000400cc00780000000000000000000000000000003c006000400078006c00440044006c0038000000000000000000000000000000fc000c000800180010001000300030003000000000000000000000000000000038004c0044006c0038004c00c4004c00780000000000000000000000000000003c0024006200620026001a00060004003c0000000000000000");
        labelTiles ??= Convert.FromHexString("000000100010003c0013003b0028002900000020007000d8008c00fc000000f4003d0009000d003d0009000900090000007400f4007400f400740064005c0000000000060003000100010001000100030000000000000000008000800040006000020006000c00180030000000000000002000300018000c00040000000000000000001800100011007d0015003500370000002000a000a000a000fc002000200024003d001c001c0010002300000000002000fc00200020002000fe0000000000000001000100030006001c0003000100000080000000fc00080018003000e00003000f001e00060006000700060000008000fc00040004000400fc000400000000003e0011001100130013003d003500c000f80090003000fc0024002400fc003500150015001f0013000200000000002400fc002400240024003c00000000000000000018000c000000000038000800000020002000200060006000600060000800080008000a000c0019000300000060007000d000d80088008c000400000000003f0037003700370037007f0037000000c4005400540054005400f4005400270026002600260026003f000000000054005400440044004400dc00000000000000000078005900530056005700580000004000c000a00018000800f00040004f0048007a0042004600440041000000f80040005000580048004800c0000000000006003c002e001e003f001e003f0000000000fc0024002400b4006c006c0028003f0029003f0029003f002100000024006c00bc002400240024006c00000000003f00010001001f001800190019000000fc0000000000f80018009800980019001900190003001c00300000000000980098004800700018000400000000000000000033001b000300030003003a0000001800f80000000000fc00080098001a001a001e001d003c00270000000000d0007000f8008c000000fc0000000000000000003f002000200027002400240000000000fc0004000400e40024002400240024002700200020003f002000000024002400e40004000400fc0004000000010031001b000200000007003800180060006000fc0060006000fc00b000b00019001b001e001c003600230000000000b40034001c0000000400fc00000000000000010001003f0020002f0000000000000000008000fc000400f4007000c00001003f000100010001000100070000008000fc008000800080008000000000");

        // HUD item descriptions are selected after drawing and uploaded after NMI.
    }

    public static bool Active() => rom != null;

    private static int Offset(int address) => ((address >> 16 & 0x7f) << 15) + (address & 0x7fff);
    private static bool Fits(int total, int offset, int length) =>
        offset >= 0 && length >= 0 && offset <= total - length;

    private static byte[] Read(int address, int size)
    {
        var bytes = new byte[size];
        Buffer.BlockCopy(rom, Offset(address), bytes, 0, size);
        return bytes;
    }

    private static int Word(int fileOffset) => rom[fileOffset] | (rom[fileOffset + 1] << 8);

    private static void Upload(int wordAddress, int romAddress, int byteCount)
    {
        if (rom == null || wordAddress < 0 || byteCount < 0)
            return;
        int source = Offset(romAddress);
        long destination = (long)wordAddress * 2;
        var vram = ZeldaRtl.Env.vram;
        if (destination > int.MaxValue || !Fits(rom.Length, source, byteCount) ||
            !Fits(vram.Length * 2, (int)destination, byteCount))
            return;
        Buffer.BlockCopy(rom, source, vram, (int)destination, byteCount);
    }

    public static void AfterFileFont()
    {
        if (rom == null)
            return;
        // Keep the ROM's original digit/arrow sprites and replace the font area
        // used by the Chinese file-select, copy and erase labels.
        Upload(0x7d00, 0x3e8000, 0x580);
    }

    private static void RomRow(int row, int column, int address, int size)
    {
        Upload(FileMap + row * 32 + column, address, size * 2);
    }

    private static void Map(int row, int column, int tile)
    {
        ZeldaRtl.Env.vram[FileMap + row * 32 + column] = (ushort)tile;
    }

    private static void BigChar(int row, int column, int tile, int palette)
    {
        Map(row, column, palette | tile);
        Map(row, column + 1, palette | (tile + 1));
        Map(row + 1, column, palette | (tile + 2));
        Map(row + 1, column + 1, palette | (tile + 3));
    }

    private static void SmallChar(int row, int column, int tile, int palette)
    {
        Map(row, column, palette | tile);
        Map(row + 1, column, palette | (tile + 1));
    }

    private static void Latin(int row, int column, char letter)
    {
        int at = LatinNames.IndexOf(letter);
        if (at >= 0)
            SmallChar(row, column, LatinTiles + 2 * at, 0x3c00);
    }

    private static void Label(int row, int column, string words)
    {
        for (int i = 0; i < words.Length; i++)
            BigChar(row, column + i * 2, LabelTiles + LabelNames.IndexOf(words[i]) * 4, 0x3c00);
    }

    private static int PageOffset(int p) => p < 7 ? Offset(0x288000) + p * 0x1200 : Offset(0x298000) + (p - 7) * 0x1200;
    private static int KeyCode(int p, int cell) => Word(Offset(0x2a8000) + (p * PageGlyphs + cell) * 2);

    public static void BeginName(int slot)
    {
        page = keysY = 0;
        keysX = 4;
        name ??= new ushort[4];
        name[0] = 0x8241; // 林
        name[1] = 0x806c; // 克
        name[2] = name[3] = Blank;
        nameLength = 2;
        beforeName ??= new byte[SlotSize];
        Buffer.BlockCopy(ZeldaRtl.Env.sram, slot * SlotSize, beforeName, 0, SlotSize);
        beforeNameFont ??= new ushort[0x1000];
        Array.Copy(ZeldaRtl.Env.vram, Font, beforeNameFont, 0, beforeNameFont.Length);
    }

    // 0: editing, 1: let InitializeSaveFile commit, 2: return without a save.
    public static int TickName(int slot)
    {
        if (name == null)
            BeginName(slot);
        int high = Ram.filtered_joypad_H;
        int low = Ram.filtered_joypad_L;
        if ((high & 0x20) != 0)
        {
            Buffer.BlockCopy(beforeName, 0, ZeldaRtl.Env.sram, slot * SlotSize, SlotSize);
            RestoreFileFont();
            return 2;
        }
        if ((high & 0x10) != 0 && nameLength != 0)
        {
            byte[] sram = ZeldaRtl.Env.sram;
            for (int i = 0; i < 4; i++)
            {
                int code = name[i];
                int at = slot * SlotSize + NameOffset + i * 2;
                sram[at] = (byte)code;
                sram[at + 1] = (byte)(code >> 8);
            }
            RestoreFileFont();
            return 1;
        }
        if ((high & 0x80) != 0 && nameLength > 0)
            name[--nameLength] = Blank;
        if ((low & 0x10) != 0)
            page = (page + 1) % KeyboardPages;
        if ((low & 0x20) != 0)
            page = (page + KeyboardPages - 1) % KeyboardPages;
        if ((high & 1) != 0) keysX = (keysX + 1) % 12;
        if ((high & 2) != 0) keysX = (keysX + 11) % 12;
        if ((high & 4) != 0) keysY = (keysY + 1) % 9;
        if ((high & 8) != 0) keysY = (keysY + 8) % 9;
        if ((low & 0x80) != 0 && nameLength < 4)
        {
            int code = keysX < 4 ? 0x4000 | LatinNames[keysY * 4 + keysX] :
                0x8000 | KeyCode(page, keysY * 8 + keysX - 4);
            if (code != 0x8000)
                name[nameLength++] = (ushort)code;
        }
        return 0;
    }

    private static void RestoreFileFont()
    {
        Ram.selectfile_var8 = 0;
        Array.Copy(beforeNameFont, 0, ZeldaRtl.Env.vram, Font, beforeNameFont.Length);
    }

    private static void DrawNameLetter(int code, int row, int col, int tile)
    {
        if ((code & 0x8000) != 0)
        {
            int id = code & 0x7fff;
            if (id >= glyphSources.Length || glyphSources[id] == 0)
                return;
            Buffer.BlockCopy(rom, glyphSources[id], ZeldaRtl.Env.vram, (Font + tile * 8) * 2, 64);
            BigChar(row, col, tile, 0x1c00);
        }
        else if ((code & 0x4000) != 0)
        {
            int i = LatinNames.IndexOf((char)(code & 0x7f));
            if (i >= 0)
            {
                Buffer.BlockCopy(latinTiles, i * 32, ZeldaRtl.Env.vram, (Font + tile * 8) * 2, 32);
                SmallChar(row, col, tile, 0x1c00);
            }
        }
    }

    private static void DrawName()
    {
        Ram.irq_flag = 0;
        Ram.BG3HOFS_copy2 = Ram.BG3VOFS_copy2 = 0;
        ZeldaRtl.PpuWriteWord(0x11, 0);
        ZeldaRtl.PpuWriteWord(0x12, 0);
        var vram = ZeldaRtl.Env.vram;
        int background = ZeldaRtl.Env.ppu.bgLayer[0].tilemapAdr;
        Array.Fill(vram, (ushort)0x0890, background + 2 * 32 + 3, 8);
        Array.Fill(vram, (ushort)0x0890, background + 3 * 32 + 3, 8);
        for (int row = 7; row <= 26; row++)
            vram[background + row * 32 + 15] = vram[background + row * 32 + 14];
        Array.Fill(vram, (ushort)Blank, FileMap, 0x1000);
        Array.Clear(vram, Font + Blank * 8, 8);
        Buffer.BlockCopy(rom, PageOffset(page), vram, Font * 2, 0x1200);
        Buffer.BlockCopy(latinTiles, 0, vram, (Font + LatinTiles * 8) * 2, latinTiles.Length);
        Buffer.BlockCopy(labelTiles, 0, vram, (Font + LabelTiles * 8) * 2, labelTiles.Length);

        Label(2, 3, "输入姓名");
        Latin(4, 3, 'A');
        Label(4, 4, "选字");
        const string select = "SELECT";
        for (int i = 0; i < select.Length; i++)
            Latin(4, 9 + i, select[i]);
        Label(4, 15, "返回");
        for (int i = 0; i < 4; i++)
            // Start the preview one tile farther right; four 16x16 glyphs still fit in columns 20-27.
            DrawNameLetter(name[i], 3, 20 + i * 2, 0x1d0 + i * 4);

        for (int y = 0; y < 9; y++)
        {
            int row = 7 + y * 2;
            for (int x = 0; x < 4; x++)
                Latin(row, 3 + x * 2, LatinNames[y * 4 + x]);
            for (int x = 0; x < 8; x++)
                BigChar(row, 13 + x * 2, (y * 8 + x) * 4, 0x1c00);
        }

        int cursor = 7 + 2 * keysY;
        if (keysX < 4)
        {
            int glyph = LatinTiles + (keysY * 4 + keysX) * 2;
            Array.Copy(vram, Font + glyph * 8, vram, Font + 0x1e0 * 8, 16);
            vram[Font + 0x1e1 * 8 + 7] = 0xff00;
            SmallChar(cursor, 3 + 2 * keysX, 0x1e0, 0x1c00);
        }
        else
        {
            int glyph = (keysY * 8 + keysX - 4) * 4;
            Array.Copy(vram, Font + glyph * 8, vram, Font + 0x1e0 * 8, 32);
            vram[Font + 0x1e2 * 8 + 7] = vram[Font + 0x1e3 * 8 + 7] = 0xff00;
            BigChar(cursor, 13 + 2 * (keysX - 4), 0x1e0, 0x1c00);
        }
        Latin(25, 3, 'B');
        Label(25, 4, "删除");
        Latin(25, 9, 'L');
        Latin(25, 10, 'R');
        Label(25, 11, "翻页");
        Latin(25, 15, (char)('1' + page));
        const string start = "START";
        for (int i = 0; i < start.Length; i++)
            Latin(25, 17 + i, start[i]);
        Label(25, 22, "确认");
    }

    private static bool HasNewName(byte[] sram, int offset)
    {
        for (int i = 0; i < 4; i++)
            if ((sram[offset + i * 2 + 1] & 0xc0) != 0)
                return true;
        return false;
    }

    internal static bool HasTaggedName(byte[] sram, int offset) => HasNewName(sram, offset);

    internal static bool TryGetNameLetters(byte[] sram, int offset, out string[] letters)
    {
        var decoded = new string[4];
        for (int i = 0; i < 4; i++)
        {
            int code = SramWord(sram, offset + i * 2);
            if (code == Blank)
            {
                decoded[i] = " ";
                continue;
            }
            if ((code & 0x8000) != 0)
            {
                int glyph = code & 0x7fff;
                string character = glyph switch
                {
                    0x241 => "林",
                    0x06c => "克",
                    _ => JapaneseMessages.CharacterOf(glyph + 0x200),
                };
                if (string.IsNullOrEmpty(character))
                {
                    letters = null;
                    return false;
                }
                decoded[i] = character;
                continue;
            }
            if ((code & 0xff80) == 0x4000 && LatinNames.IndexOf((char)(code & 0x7f)) >= 0)
            {
                decoded[i] = ((char)(code & 0x7f)).ToString();
                continue;
            }
            letters = null;
            return false;
        }
        int length = decoded.Length;
        while (length > 0 && decoded[length - 1] == " ")
            length--;
        letters = decoded.AsSpan(0, length).ToArray();
        return length > 0;
    }

    internal static bool TryEncodeName(string[] letters, out ushort[] codes, out string[] encodedLetters)
    {
        codes = new ushort[4];
        Array.Fill(codes, (ushort)Blank);
        var saved = new System.Collections.Generic.List<string>(4);
        int length = Math.Min(4, letters?.Length ?? 0);
        while (length > 0 && letters[length - 1] == " ")
            length--;
        for (int i = 0; i < length; i++)
        {
            string letter = letters[i];
            if (letter == " ")
            {
                codes[i] = Blank;
                saved.Add(letter);
            }
            else if (letter?.Length == 1 && LatinNames.IndexOf(letter[0]) >= 0)
            {
                codes[i] = (ushort)(0x4000 | letter[0]);
                saved.Add(letter);
            }
            else
            {
                int glyph = letter switch
                {
                    "林" => 0x241,
                    "克" => 0x06c,
                    _ => JapaneseMessages.CharacterCode(letter) is int textCode && textCode >= 0x200
                        ? textCode - 0x200
                        : -1,
                };
                bool knownDefault = letter is "林" or "克";
                if (glyph < 0 || glyph >= 0x8000 ||
                    !knownDefault && (glyphSources == null || glyph >= glyphSources.Length || glyphSources[glyph] == 0))
                {
                    codes = null;
                    encodedLetters = null;
                    return false;
                }
                codes[i] = (ushort)(0x8000 | glyph);
                saved.Add(letter);
            }
        }
        if (length == 0)
        {
            codes = null;
            encodedLetters = null;
            return false;
        }
        encodedLetters = saved.ToArray();
        return true;
    }

    private static int SramWord(byte[] sram, int at) => sram[at] | (sram[at + 1] << 8);

    private static void DrawFileNames()
    {
        byte[] sram = ZeldaRtl.Env.sram;
        for (int slot = 0; slot < 3; slot++)
        {
            int at = slot * SlotSize;
            int nameAt = at + NameOffset;
            if (SramWord(sram, at + 0x3e5) != 0x55aa || !HasNewName(sram, nameAt))
                continue;
            DrawTaggedName(sram, slot, 9 + slot * 4, 11);
        }
    }

    private static void DrawTaggedName(byte[] sram, int slot, int row, int col)
    {
        var vram = ZeldaRtl.Env.vram;
        int dst = FileMap + row * 32 + col;
        Array.Fill(vram, (ushort)Blank, dst, 8);
        Array.Fill(vram, (ushort)Blank, dst + 32, 8);
        for (int i = 0; i < 4; i++)
            DrawNameLetter(SramWord(sram, slot * SlotSize + NameOffset + i * 2),
                row, col + i * 2, slot * 16 + i * 4);
    }

    internal static bool WriteFileActionNameToStripes(byte[] sram, int slot, int dst, int rowPitch)
    {
        if (rom == null || !JapaneseMessages.Chinese || (uint)slot >= 3 || rowPitch < 8 || dst < 0 ||
            dst > Ram.g_ram.Length - (rowPitch + 8) * 2)
            return false;

        int nameAt = slot * SlotSize + NameOffset;
        if (!HasNewName(sram, nameAt))
            return false;

        Span<int> glyphs = stackalloc int[4];
        Span<bool> wide = stackalloc bool[4];
        for (int i = 0; i < glyphs.Length; i++)
        {
            int code = SramWord(sram, nameAt + i * 2);
            if (code == Blank)
                continue;
            if ((code & 0x8000) != 0)
            {
                int id = code & 0x7fff;
                if (id >= glyphSources.Length || glyphSources[id] == 0)
                    return false;
                glyphs[i] = id;
                wide[i] = true;
            }
            else if ((code & 0x4000) != 0)
            {
                int letter = LatinNames.IndexOf((char)(code & 0x7f));
                if (letter < 0)
                    return false;
                glyphs[i] = letter;
            }
            else
                return false;
        }

        int lowerDst = dst + rowPitch * 2;
        if (!TryGetStripeVramWord(dst, out int upperVram, out int upperRoom) ||
            !TryGetStripeVramWord(lowerDst, out int lowerVram, out int lowerRoom) ||
            upperVram < FileMap || lowerVram < FileMap ||
            upperVram > ZeldaRtl.Env.vram.Length - 8 || lowerVram > ZeldaRtl.Env.vram.Length - 8)
            return false;
        int transferCells = Math.Min(8, Math.Min(upperRoom, lowerRoom));
        actionNameVram[slot, 0] = upperVram;
        actionNameVram[slot, 1] = lowerVram;

        var vram = ZeldaRtl.Env.vram;
        Span<ushort> upper = stackalloc ushort[8];
        Span<ushort> lower = stackalloc ushort[8];
        upper.Fill(Blank);
        lower.Fill(Blank);
        for (int i = 0; i < glyphs.Length; i++)
        {
            if (glyphs[i] == 0 && SramWord(sram, nameAt + i * 2) == Blank)
                continue;

            int tile = slot * 16 + i * 4;
            if (wide[i])
            {
                Buffer.BlockCopy(rom, glyphSources[glyphs[i]], vram, (Font + tile * 8) * 2, 64);
                upper[i * 2] = (ushort)(0x1c00 | tile);
                upper[i * 2 + 1] = (ushort)(0x1c00 | (tile + 1));
                lower[i * 2] = (ushort)(0x1c00 | (tile + 2));
                lower[i * 2 + 1] = (ushort)(0x1c00 | (tile + 3));
            }
            else
            {
                Buffer.BlockCopy(latinTiles, glyphs[i] * 32, vram, (Font + tile * 8) * 2, 32);
                upper[i * 2] = (ushort)(0x1c00 | tile);
                lower[i * 2] = (ushort)(0x1c00 | (tile + 1));
            }
        }

        for (int i = 0; i < 8; i++)
        {
            vram[upperVram + i] = upper[i];
            vram[lowerVram + i] = lower[i];
        }

        // Keep the transfer inside its real packet payload. Some action-page
        // rows have room for all eight cells; narrower copy rows carry six,
        // with their last two cells retained in the exact VRAM span above.
        byte[] ram = Ram.g_ram;
        for (int i = 0; i < transferCells; i++)
        {
            BitConverter.TryWriteBytes(ram.AsSpan(dst + i * 2), upper[i]);
            BitConverter.TryWriteBytes(ram.AsSpan(lowerDst + i * 2), lower[i]);
        }
        return true;
    }

    private static void DrawCachedActionName(int slot)
    {
        if (rom == null || !JapaneseMessages.Chinese || (uint)slot >= 3 || actionNameVram[slot, 0] < FileMap || actionNameVram[slot, 1] < FileMap)
            return;
        byte[] sram = ZeldaRtl.Env.sram;
        int nameAt = slot * SlotSize + NameOffset;
        if (!HasNewName(sram, nameAt))
            return;

        Span<int> glyphs = stackalloc int[4];
        Span<bool> wide = stackalloc bool[4];
        for (int i = 0; i < glyphs.Length; i++)
        {
            int code = SramWord(sram, nameAt + i * 2);
            if (code == Blank)
                continue;
            if ((code & 0x8000) != 0)
            {
                int id = code & 0x7fff;
                if (id >= glyphSources.Length || glyphSources[id] == 0)
                    return;
                glyphs[i] = id;
                wide[i] = true;
            }
            else if ((code & 0x4000) != 0)
            {
                int letter = LatinNames.IndexOf((char)(code & 0x7f));
                if (letter < 0)
                    return;
                glyphs[i] = letter;
            }
            else
                return;
        }

        int upperVram = actionNameVram[slot, 0];
        int lowerVram = actionNameVram[slot, 1];
        if (upperVram > ZeldaRtl.Env.vram.Length - 8 || lowerVram > ZeldaRtl.Env.vram.Length - 8)
            return;
        var vram = ZeldaRtl.Env.vram;
        Span<ushort> upper = stackalloc ushort[8];
        Span<ushort> lower = stackalloc ushort[8];
        upper.Fill(Blank);
        lower.Fill(Blank);
        for (int i = 0; i < glyphs.Length; i++)
        {
            if (glyphs[i] == 0 && SramWord(sram, nameAt + i * 2) == Blank)
                continue;
            int tile = slot * 16 + i * 4;
            if (wide[i])
            {
                Buffer.BlockCopy(rom, glyphSources[glyphs[i]], vram, (Font + tile * 8) * 2, 64);
                upper[i * 2] = (ushort)(0x1c00 | tile);
                upper[i * 2 + 1] = (ushort)(0x1c00 | (tile + 1));
                lower[i * 2] = (ushort)(0x1c00 | (tile + 2));
                lower[i * 2 + 1] = (ushort)(0x1c00 | (tile + 3));
            }
            else
            {
                Buffer.BlockCopy(latinTiles, glyphs[i] * 32, vram, (Font + tile * 8) * 2, 32);
                upper[i * 2] = (ushort)(0x1c00 | tile);
                lower[i * 2] = (ushort)(0x1c00 | (tile + 1));
            }
        }
        for (int i = 0; i < 8; i++)
        {
            vram[upperVram + i] = upper[i];
            vram[lowerVram + i] = lower[i];
        }
    }

    private static bool TryGetStripeVramWord(int dataOffset, out int vramWord, out int remainingWords)
    {
        byte[] stripes = Ram.g_ram;
        for (int p = Ram.vram_upload_data_offset; p + 4 <= stripes.Length && (stripes[p] & 0x80) == 0;)
        {
            int destination = stripes[p] << 8 | stripes[p + 1];
            int flags = stripes[p + 2];
            int byteCount = ((flags << 8 | stripes[p + 3]) & 0x3fff) + 1;
            int payload = p + 4;
            if (dataOffset >= payload && dataOffset + 1 < payload + byteCount)
            {
                int byteDelta = dataOffset - payload;
                if ((byteDelta & 1) == 0 && (flags & 0x40) == 0)
                {
                    int wordDelta = byteDelta / 2;
                    vramWord = destination + wordDelta * ((flags & 0x80) != 0 ? 32 : 1);
                    remainingWords = (payload + byteCount - dataOffset) / 2;
                    return true;
                }
                break;
            }
            p = payload + byteCount;
        }
        vramWord = 0;
        remainingWords = 0;
        return false;
    }

    private static void DrawFileActionConfirm(int row)
    {
        const int glyph = 0x30;
        Buffer.BlockCopy(labelTiles, LabelNames.IndexOf('认') * 64,
            ZeldaRtl.Env.vram, (Font + glyph * 8) * 2, 64);
        BigChar(row, 7, glyph, 0x1c00);
    }

    public static bool WriteDialogueName()
    {
        if (rom == null)
            return false;
        byte[] sram = ZeldaRtl.Env.sram;
        int slot = Ram.srm_var1 / 2 - 1;
        if (slot < 0 || slot > 2)
            return false;
        int src = slot * SlotSize + NameOffset;
        if (!HasNewName(sram, src))
            return false;
        byte[] ram = Ram.g_ram;
        int dst = 0x11200 + Ram.dialogue_msg_read_pos;
        int used = 0;
        for (int i = 0; i < 4; i++)
        {
            int code = SramWord(sram, src + i * 2);
            if ((code & 0x8000) != 0)
                code = (code & 0x7fff) + 0x200;
            else if ((code & 0x4000) != 0)
            {
                int ch = code & 0x7f;
                code = ch >= 'A' ? ch - 'A' + 0xaa : ch - '0' + 0xa0;
            }
            else
                continue;
            ram[dst + used++] = (byte)(code >> 8);
            ram[dst + used++] = (byte)code;
        }
        Ram.dialogue_msg_read_pos += (ushort)used;
        Ram.dialogue_msg_src_offs++;
        return true;
    }

    public static bool DrawFileOptions()
    {
        if (rom == null)
            return false;
        RomRow(21, 5, 0x0cde64, 8);
        RomRow(22, 5, 0x0cde7e, 8);
        RomRow(23, 5, 0x0cde98, 8);
        RomRow(24, 5, 0x0cdeb6, 8);
        for (int row = 25; row <= 26; row++)
            for (int col = 5; col < 20; col++)
                Map(row, col, 0x188);
        // 「选」 from the file-select title and 「项」 from the app's own font.
        BigChar(25, 5, 0x1a0, 0x1c00);
        byte[] xiang = Convert.FromHexString(XiangGlyph);
        Buffer.BlockCopy(xiang, 0, ZeldaRtl.Env.vram, (Font + 0x1fc * 8) * 2, xiang.Length);
        BigChar(25, 7, 0x1fc, 0x1c00);
        return true;
    }

    private const string XiangGlyph = "0000007f001800190019001900190019000000fe006000fc000c002c002c002c001d003d006000000003000200000000006c006c004000d8008c000400000000";

    private static bool ChineseHudActive() => rom != null && JapaneseMessages.Chinese;

    public static void ClearItemDescription()
    {
        if (ChineseHudActive())
            inventoryDescription = 0;
    }

    public static void SetItemDescription(int item, int newInventory)
    {
        if (!ChineseHudActive() || item < 1 || item > 24)
            return;

        int address = item <= 20 ? 0x3fa004 + (item - 1) * 0x200 : 0;
        if (item == 1 && Ram.link_item_bow == 2) address = 0x3f9a04;
        if (item == 1 && Ram.link_item_bow == 4) address = 0x3f9e04;
        if (item == 5 && Ram.link_item_mushroom == 2) address = 0x3f9004;
        if (item == 13 && Ram.link_item_flute >= 2)
            address = Ram.link_item_flute == 2 ? 0x3f9204 : 0x3f9404;
        if (item == 20 && Ram.link_item_mirror == 2) address = 0x3f9604;
        if (item == 16 && newInventory != 0) address = 0x3fb804;
        if ((item == 16 && newInventory == 0) || item >= 21)
        {
            int bottle = item == 16 ? Ram.link_item_bottle_index - 1 : item - 21;
            int contents = bottle >= 0 && bottle < 4 ? Ram.g_ram[0xf35c + bottle] : 0;
            address = contents >= 1 && contents <= 8 ? 0x3f8004 + (contents - 1) * 0x200 : 0;
        }
        inventoryDescription = address;
    }

    private static void RestoreInventoryTiles(int address, int originalRom, int bytes)
    {
        if (rom == null || inventoryFontBefore == null || bytes <= 0 || (bytes & 1) != 0)
            return;
        var vram = ZeldaRtl.Env.vram;
        int src = Offset(originalRom);
        int count = bytes / 2;
        int before = address - 0x7c00;
        if (address < 0 || !Fits(vram.Length, address, count) || before < 0 ||
            !Fits(inventoryFontBefore.Length, before, count) || !Fits(rom.Length, src, bytes))
            return;
        for (int i = 0; i < bytes / 2; i++)
            if (vram[address + i] == Word(src + i * 2))
                vram[address + i] = inventoryFontBefore[address - 0x7c00 + i];
    }

    public static void AfterNmi()
    {
        if (rom == null)
            return;
        int module = Ram.main_module_index;
        if (module is not (1 or 2 or 3 or 4 or 7 or 9 or 11 or 14) && !inventoryFontLoaded)
            return;
        int sub = Ram.submodule_index;
        if (module == 4 && sub == 2 && name != null)
            DrawName();
        else if (module == 1 && sub == 4)
            DrawFileNames();
        else if ((module == 2 || module == 3) && sub >= 2)
        {
            if (module == 2 && sub == 4)
                DrawFileActionConfirm(22);
            else if (module == 3 && sub == 3)
                DrawFileActionConfirm(21);
        }
        if (JapaneseMessages.Chinese && GameCode.Has(CodeDifference.JapaneseFileSelect))
        {
            if (module == 2 && sub == 2 || module == 3 && sub is 2 or 3)
            {
                for (int slot = 0; slot < 3; slot++)
                    DrawCachedActionName(slot);
            }
            else if (module == 2 && sub is 3 or 4)
            {
                int source = BitConverter.ToUInt16(Ram.g_ram, 0xcc) >> 1;
                for (int slot = 0; slot < 3; slot++)
                    if (slot != source)
                        DrawCachedActionName(slot);
            }
        }
        if ((module == 7 || module == 9 || module == 11 || module == 14) && JapaneseMessages.Chinese)
            Upload(0x7558, 0x00cf69, 32); // 「生命」 overlays the two LIFE tiles.

        bool inventory = module == 14 && sub == 1 && JapaneseMessages.Chinese;
        if (inventory)
        {
            if (!inventoryFontLoaded)
            {
                inventoryFontBefore ??= new ushort[0x400];
                Array.Copy(ZeldaRtl.Env.vram, 0x7c00, inventoryFontBefore, 0, inventoryFontBefore.Length);
                inventoryFontLoaded = true;
            }
            Upload(0x7c00, 0x3e8804, 0x500);
            if (inventoryDescription != 0)
            {
                Upload(0x7f40, inventoryDescription, 0x100);
                uploadedDescription = inventoryDescription;
            }
            else if (uploadedDescription != 0)
            {
                RestoreInventoryTiles(0x7f40, uploadedDescription, 0x100);
                uploadedDescription = 0;
            }
        }
        else if (inventoryFontLoaded)
        {
            // The dialogue upload can already have replaced the old graphics.
            // Restore only the words that still hold the inventory's data.
            RestoreInventoryTiles(0x7c00, 0x3e8804, 0x500);
            if (uploadedDescription != 0)
                RestoreInventoryTiles(0x7f40, uploadedDescription, 0x100);
            uploadedDescription = 0;
            inventoryFontLoaded = false;
        }
    }
}
