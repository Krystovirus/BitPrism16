using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;

namespace Triforge.ZeldaGame;

/// <summary>
/// The Japanese version's messages as text and back (its own format: kana and kanji, no dictionary; the game reads
/// them with CodeDifference.JapaneseText): the API's game messages and the mods' texts when the game's data holds the
/// Japanese text (its dialogue's flags 4). The notation is the one of the other languages' texts (zelda3's
/// assets/dialogue.txt): the characters themselves, [commands] with their two-digit numbers, numbered as the USA's
/// commands (the Japanese ones are the same from 0x67); a glyph with no name of its own, or one whose name an earlier
/// glyph has, is written [#hh] (a kanji [#1hh]).
/// <para>The bytes: 00-F5 a character, FF a space, FD nn kanji nn, F6 scroll, F7-F9 lines 1-3, FA wait for a key,
/// FB the end, FC nn the speed, FE xx [nn] the command xx (a parameter for 6B-6E and 77-7A).</para>
/// </summary>
public static partial class JapaneseMessages
{
    /// <summary>The game's data holds the Japanese text.</summary>
    public static bool InUse => (ZeldaRtl.Env.dialogue_flags & 4) != 0;

    /// <summary>The Chinese own-text format shares the Japanese engine and adds the European-code flag.</summary>
    internal static bool Chinese => ZeldaRtl.Env is { } env && IsChineseFlags(env.dialogue_flags);

    internal static bool IsChineseFlags(byte flags) => (flags & 0x0c) == 0x0c;

    // the commands by their number - 0x67 (the USA's names: TextLanguages' CommandNames)
    private static readonly string[] kCommands = {
        "NextPic", "Choose", "Item", "Name", "Window", "Number", "Position", "ScrollSpd", "Selchg", "Unused_Crash",
        "Choose3", "Choose2", "Scroll", "1", "2", "3", "Color", "Wait", "Sound", "Speed", "Unused_Mark", "Unused_Mark2",
        "Clear", "Waitkey",
    };

    private static bool HasParameter(int xx) => xx is >= 0x6b and <= 0x6e or >= 0x77 and <= 0x7a;

    private static byte[] s_bank;
    private static byte[] s_source;
    private static int s_sourceOffset;
    private static int[] s_starts;
    private static Dictionary<string, int> s_codes;

    /// <summary>The number of messages, in the USA's numbers.</summary>
    public static int Count
    {
        get
        {
            MemBlk numbers = TypeHelpers.FindIndexInMemblk(ZeldaRtl.Env.dialogue_blk, 1);
            return numbers.ptr == null ? 0 : numbers.size / 2;
        }
    }

    /// <summary>A message's bytes up to its end (FB included), by its USA number; null when the version has none.</summary>
    public static byte[] Bytes(int message)
    {
        MemBlk numbers = TypeHelpers.FindIndexInMemblk(ZeldaRtl.Env.dialogue_blk, 1);
        if (message < 0 || message * 2 + 1 >= numbers.size)
            return null;
        int own = numbers.ptr[numbers.offset + message * 2] | numbers.ptr[numbers.offset + message * 2 + 1] << 8;
        Index();
        if (own == 0xffff || own >= s_starts.Length - 1)
            return null;
        return s_bank.AsSpan(s_starts[own], s_starts[own + 1] - s_starts[own]).ToArray();
    }

    /// <summary>The byte offset of an own-text message in its compiled message bank, or -1 if it is absent.</summary>
    internal static int MessageStart(int message)
    {
        Index();
        return message >= 0 && message < s_starts.Length - 1 ? s_starts[message] : -1;
    }

    // where each message starts in the bank (as the game's CreateMessagePointers walks it)
    private static void Index()
    {
        MemBlk m = TypeHelpers.FindIndexInMemblk(ZeldaRtl.Env.dialogue_blk, 0);
        if (s_bank != null && ReferenceEquals(s_source, m.ptr) && s_sourceOffset == m.offset && s_bank.Length == m.size)
            return;
        s_source = m.ptr;
        s_sourceOffset = m.offset;
        s_bank = m.ptr.AsSpan(m.offset, m.size).ToArray();
        s_starts = BuildMessageStarts(s_bank, Chinese);
    }

    internal static int[] BuildMessageStarts(byte[] bank, bool chinese)
    {
        var starts = new List<int> { 0 };
        for (int i = 0; i < bank.Length;)
        {
            int b = bank[i++];
            if (b == 0xfb)
                starts.Add(i);
            else if (b is 0xfc or 0xfd)
                i++;
            else if (chinese && b is >= 0x80 and < 0xd0)
                i++;
            else if (b == 0xfe && i < bank.Length)
                i += HasParameter(bank[i]) ? 2 : 1;
            if (i > bank.Length)
                throw new InvalidDataException("A message command or Chinese glyph is truncated.");
        }
        return starts.ToArray();
    }

    /// <summary>A message as text (the notation above), by its USA number; null when the version has none.</summary>
    public static string Read(int message) => Bytes(message) is { } b ? Decode(b) : null;

    /// <summary>Bytes of a message as text.</summary>
    public static string Decode(byte[] p) => Decode(p, Chinese);

    internal static string Decode(byte[] p, bool chinese)
    {
        var sb = new StringBuilder();
        for (int i = 0; i < p.Length;)
        {
            int b = p[i++];
            if (chinese && b is >= 0x80 and < 0xd0)
            {
                int code = DecodeChineseGlyphCode(b, At(p, i++));
                sb.Append("[#").Append(code.ToString("X4", CultureInfo.InvariantCulture)).Append(']');
                continue;
            }
            switch (b)
            {
                case 0xfb: return sb.ToString();
                case 0xf6: sb.Append("[Scroll]"); break;
                case 0xf7: case 0xf8: case 0xf9: sb.Append('[').Append(b - 0xf6).Append(']'); break;
                case 0xfa: sb.Append("[Waitkey]"); break;
                case 0xfc: sb.Append("[Speed ").Append(At(p, i++).ToString("D2")).Append(']'); break;
                case 0xfd: sb.Append(Character(0x100 | At(p, i++))); break;
                case 0xfe:
                {
                    int xx = At(p, i++);
                    string name = xx is >= 0x67 and <= 0x7e ? kCommands[xx - 0x67] : $"#FE{xx:X2}";
                    sb.Append('[').Append(name);
                    if (HasParameter(xx))
                        sb.Append(' ').Append(At(p, i++).ToString("D2"));
                    sb.Append(']');
                    break;
                }
                default: sb.Append(Character(b)); break;
            }
        }
        return sb.ToString();
    }

    private static int At(byte[] p, int i) => i < p.Length ? p[i] : 0;

    internal static int DecodeChineseGlyphCode(int first, int second) =>
        first is >= 0x80 and < 0xd0 ? ((first - 0x7e) << 8) | second : -1;

    // a glyph as text: its name, or [#hh] when it has none or an earlier glyph has the same
    private static string Character(int code)
    {
        Codes();
        string c = kCharacters[code];
        return c.Length > 0 && s_codes.TryGetValue(c, out int first) && first == code ? c : $"[#{code:X2}]";
    }

    private static void Codes()
    {
        if (s_codes != null)
            return;
        var d = new Dictionary<string, int>(StringComparer.Ordinal);
        for (int i = 0; i < kCharacters.Length; i++)
            if (kCharacters[i].Length > 0)
                d.TryAdd(kCharacters[i], i);
        s_codes = d;
    }

    /// <summary>A glyph of the Japanese font as text (jpdasm's name of it; empty: none).</summary>
    public static string CharacterOf(int code) => code >= 0 && code < kCharacters.Length ? kCharacters[code] : "";

    /// <summary>A character's code in the Japanese font (0x100 on: a kanji), or -1 when it has none.</summary>
    public static int CharacterCode(string c)
    {
        Codes();
        return s_codes.TryGetValue(c, out int code) ? code : -1;
    }

    /// <summary>
    /// A text written for any version of the game (a mod's, in Latin letters) in the Japanese font's characters:
    /// the font has A-Z but only a-q, so a text with a lowercase letter the font lacks is written in capitals; accents
    /// are taken away (é: e), the marks the font lacks become its nearest ones (. 。, - －, ~ 〜, ... ⋯, ( 『, ) 』,
    /// " ', > ▶), any other character a space. The answers of a question are put where this version's own are
    /// (<see cref="Answers"/>). [commands] stay as they are; a text the font can write is unchanged.
    /// </summary>
    public static string ToFont(string text)
    {
        Codes();
        text = Answers(text);
        bool capitals = false;
        foreach (char ch in Strip(text))
            if (ch is >= 'a' and <= 'z' && !s_codes.ContainsKey(ch.ToString()))
                capitals = true;
        var sb = new StringBuilder();
        var e = StringInfo.GetTextElementEnumerator(text);
        while (e.MoveNext())
        {
            string el = e.GetTextElement();
            if (el == "[" && text.IndexOf(']', e.ElementIndex) is int close and >= 0)
            {
                sb.Append(text, e.ElementIndex, close - e.ElementIndex + 1);
                while (e.ElementIndex < close && e.MoveNext()) { }
                continue;
            }
            if (s_codes.ContainsKey(el) && !(capitals && el.Length == 1 && el[0] is >= 'a' and <= 'z'))
            {
                sb.Append(el);
                continue;
            }
            string c = Strip(el);
            if (capitals || !s_codes.ContainsKey(c))
                c = c.ToUpperInvariant();
            c = c switch
            {
                "." => "。", "-" => "－", "~" => "〜", "…" => "⋯", "(" => "『", ")" => "』", "\"" => "'", "’" => "'",
                ";" => ",", ":" => ",", ">" => "▶", "\n" or "\r" => el, _ => c,
            };
            sb.Append(s_codes.ContainsKey(c) || c is "\n" or "\r" ? c : " ");
        }
        return sb.ToString();
    }

    // The answers of a question written for another version, its arrow ">" as wide as two spaces and a space after it: here the
    // arrow is as wide as a letter, the answers start right after it, and it is where the game draws it again as it moves.
    private static string Answers(string text)
    {
        if (!text.Contains("[Choose", StringComparison.Ordinal))
            return text;
        for (int arrow = text.IndexOf('>'); arrow >= 0; arrow = text.IndexOf('>', arrow + 1))
        {
            int line = arrow;
            while (line > 0 && text[line - 1] == ' ') line--;
            if (line > 0 && text[line - 1] is not (']' or '\n'))
                continue;   // (a > in a sentence)
            string column = new(' ', text.Contains("[Choose]", StringComparison.Ordinal) ? ArrowColumn() : 0);
            return text[..line] + column + "▶" + System.Text.RegularExpressions.Regex.Replace(text[(arrow + 1)..].TrimStart(' '), @"(\[[123]\]|\[Scroll\]|\n) *", "$1 " + column);
        }
        return text;
    }

    // Where the arrow of a question with two answers under it is: in the game's own message that draws it on the first one.
    private static int ArrowColumn()
    {
        string message = Read(1) ?? "";
        int arrow = message.IndexOf('▶'), column = 0;
        while (column < arrow && message[arrow - 1 - column] == ' ') column++;
        return column;
    }

    // a text without its accents (é: e)
    private static string Strip(string s)
    {
        var sb = new StringBuilder();
        foreach (char ch in s.Normalize(NormalizationForm.FormD))
            if (CharUnicodeInfo.GetUnicodeCategory(ch) != UnicodeCategory.NonSpacingMark)
                sb.Append(ch);
        return sb.ToString().Normalize(NormalizationForm.FormC);
    }

    /// <summary>A text (the notation above) as the message's bytes, its end (FB) last. Throws on an unknown [command]
    /// or a character the font lacks.</summary>
    public static byte[] Encode(string text)
    {
        var o = new List<byte>();
        var e = StringInfo.GetTextElementEnumerator(text);
        while (e.MoveNext())
        {
            string el = e.GetTextElement();
            if (el == "[")
            {
                int close = text.IndexOf(']', e.ElementIndex);
                if (close < 0)
                    throw new FormatException("An unclosed [ in the text.");
                Command(text.Substring(e.ElementIndex + 1, close - e.ElementIndex - 1), o);
                while (e.ElementIndex < close && e.MoveNext()) { }
                continue;
            }
            int code = CharacterCode(el);
            if (code < 0)
                throw new FormatException($"The Japanese font has no '{el}'.");
            Glyph(code, o);
        }
        o.Add(0xfb);
        return o.ToArray();
    }

    private static void Glyph(int code, List<byte> o)
    {
        o.AddRange(EncodeGlyphBytes(code, Chinese));
    }

    internal static byte[] EncodeGlyphBytes(int code, bool chinese)
    {
        if (chinese && code >= 512)
        {
            if (code >= 0x5200)
                throw new FormatException("Chinese glyph code is out of range.");
            return new[] { (byte)(0x7e + (code >> 8)), (byte)code };
        }
        return code >= 0x100 ? new[] { (byte)0xfd, (byte)code } : new[] { (byte)code };
    }

    internal static int ChineseGlyphWidth(int glyph) => glyph >= 0x4000 ? 1 : 2;

    /// <summary>Copies one Chinese ROM glyph's two tile rows into the dialogue pixel buffer.</summary>
    internal static void CopyChineseGlyph(byte[] firstFont, int firstOffset, int firstSize,
        byte[] secondFont, int secondOffset, int secondSize, int glyph, byte[] pixels, int dest)
    {
        bool isNarrow = glyph >= 0x4000;
        int bytesPerRow = isNarrow ? 16 : 32;
        int sourceOffset = isNarrow ? (glyph - 0x4000) * 32 : glyph * 64;
        byte[] source = isNarrow ? secondFont : firstFont;
        int sourceBase = isNarrow ? secondOffset : firstOffset;
        int sourceSize = isNarrow ? secondSize : firstSize;
        if (glyph < 0 || (long)sourceOffset + bytesPerRow * 2 > sourceSize ||
            sourceBase < 0 || (long)sourceBase + sourceSize > source.Length ||
            dest < 0 || (long)dest + 320 + bytesPerRow > pixels.Length)
            throw new InvalidDataException($"Chinese glyph {glyph:X4} is outside its font or pixel buffer.");
        Array.Copy(source, sourceBase + sourceOffset, pixels, dest, bytesPerRow);
        Array.Copy(source, sourceBase + sourceOffset + bytesPerRow, pixels, dest + 320, bytesPerRow);
    }

    private static void Command(string cmd, List<byte> o)
    {
        if (cmd.StartsWith('#'))
        {
            Glyph(int.Parse(cmd.AsSpan(1), NumberStyles.HexNumber), o);
            return;
        }
        string[] parts = cmd.Split(' ');
        int? param = parts.Length > 1 ? int.Parse(parts[1], CultureInfo.InvariantCulture) : null;
        switch (parts[0])
        {
            case "Scroll": o.Add(0xf6); return;
            case "1": case "2": case "3": o.Add((byte)(0xf6 + parts[0][0] - '0')); return;
            case "Waitkey": o.Add(0xfa); return;
            case "Speed": o.Add(0xfc); o.Add((byte)(param ?? 0)); return;
        }
        int k = Array.IndexOf(kCommands, parts[0]);
        if (k < 0)
            throw new FormatException($"Unknown command [{cmd}].");
        o.Add(0xfe);
        o.Add((byte)(0x67 + k));
        if (HasParameter(0x67 + k))
            o.Add((byte)(param ?? 0));
    }
}
