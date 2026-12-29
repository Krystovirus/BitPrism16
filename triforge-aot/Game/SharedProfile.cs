using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text.Json.Nodes;

#if LAUNCHER
namespace Triforge.Launcher;   // (the launcher's own: on Android it is in one program with the game)
#else
namespace Triforge;
#endif

/// <summary>
/// A profile in a folder shared between the player's computers (the launcher's Settings: a cloud drive's). The computer that plays
/// it leaves a note in it, playing.json: that it plays, then, once the game is over, what the game files are. From it the others know
/// that the profile is still open somewhere else, or that the cloud has not brought them all of its last game yet: played then, one of
/// the two games would be lost. A computer is known by a number drawn at random, never by its name.
/// The same file is built into the game and the launcher (which does not reference it).
/// </summary>
internal static class SharedProfile
{
    public const string NoteName = "playing.json";

    /// <summary>What stands in the way of playing it here: nothing, it is open on another computer, or some of its files have not come yet.</summary>
    public enum Trouble { None, Open, Coming }

    /// <summary>The computer playing, as the launcher told the game (--shared-profile); null: the profile is this computer's own.</summary>
    public static string Player { get; set; }

    // made again by each computer, or never a loss: not waited for (a hack's in its own folder of the saves too)
    private static readonly string[] s_notWaited = { "previews", "moments" };

    /// <summary>That computer begins to play the profile.</summary>
    public static void Begins(string profile, string computer) => Write(profile, new JsonObject { ["computer"] = computer, ["playing"] = true, ["at"] = Now });

    /// <summary>...its game is over (or its game files were changed by the launcher): what they are now.</summary>
    public static void Ends(string profile, string computer)
    {
        var files = new JsonObject();
        foreach (var (name, file) in Files(profile))
            if (Print(file) is { } print)
                files[name] = print;
        Write(profile, new JsonObject { ["computer"] = computer, ["playing"] = false, ["at"] = Now, ["files"] = files });
    }

    /// <summary>That computer began to play it and did not say its game is over (it crashed).</summary>
    public static bool LeftBy(string profile, string computer) => Read(profile) is { } n && (string)n["computer"] == computer && (bool?)n["playing"] == true;

    /// <summary>Whether that computer may play it now, since when it is open elsewhere, how many files are still to come.</summary>
    public static (Trouble What, DateTime At, int Files) Look(string profile, string computer)
    {
        if (Read(profile) is not { } note || (string)note["computer"] is not { } other || other == computer)
            return default;
        DateTime.TryParse((string)note["at"], CultureInfo.InvariantCulture, DateTimeStyles.RoundtripKind, out var at);
        if ((bool?)note["playing"] == true)
            return (Trouble.Open, at.ToLocalTime(), 0);
        int missing = 0;
        foreach (var (name, print) in note["files"] as JsonObject ?? new())
            if (Print(Path.Combine(profile, "saves", name)) != (string)print)
                missing++;
        return missing == 0 ? default : (Trouble.Coming, at.ToLocalTime(), missing);
    }

    private static string Now => DateTime.UtcNow.ToString("o", CultureInfo.InvariantCulture);

    // What a file holds, in a few letters; null: it cannot be read (not there).
    private static string Print(string file)
    {
        try
        {
            using var f = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
            return Convert.ToHexString(SHA256.HashData(f), 0, 8);
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { return null; }
    }

    private static IEnumerable<(string Name, string File)> Files(string profile)
    {
        string saves = Path.Combine(profile, "saves");
        if (!Directory.Exists(saves))
            yield break;
        foreach (string f in Directory.EnumerateFiles(saves, "*", SearchOption.AllDirectories))
        {
            string name = Path.GetRelativePath(saves, f).Replace('\\', '/');
            if (!name.Split('/').SkipLast(1).Any(s_notWaited.Contains) && !name.EndsWith(".tmp", StringComparison.OrdinalIgnoreCase) && Path.GetFileName(f)[0] is not ('.' or '~'))
                yield return (name, f);
        }
    }

    private static JsonNode Read(string profile)
    {
        try
        {
            string note = Path.Combine(profile, NoteName);
            return File.Exists(note) && JsonNode.Parse(File.ReadAllText(note)) is JsonObject o ? o : null;
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or System.Text.Json.JsonException) { return null; }
    }

    private static void Write(string profile, JsonObject note)
    {
        try { File.WriteAllText(Path.Combine(profile, NoteName), note.ToJsonString()); }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { }   // (the game is played all the same)
    }
}
