using System;
using System.Collections.Generic;
using System.IO;

namespace Triforge;

/// <summary>
/// Which folders are really the player's: all of them, but in a Flatpak. That one sees a system made for it: its home folder is
/// an empty one that goes away with the program, and only what it was given (tools/release/flatpak.sh: the downloads, a card; more if the
/// player says so) is theirs. A file written anywhere else seems to be kept, and is lost. The system tells them apart: what is
/// given is mounted there, the rest is in memory.
/// The same file is built into the game and the launcher (which does not reference it).
/// </summary>
internal static class SharedFolders
{
    /// <summary>A folder of the player's system seen from the Flatpak, or a part of its own in memory.</summary>
    internal readonly record struct Mount(string At, bool Memory, bool ReadOnly);

    private static readonly List<Mount> s_mounts = File.Exists("/.flatpak-info") ? Mounts("/proc/self/mountinfo") : null;

    /// <summary>What is in it is the player's.</summary>
    public static bool Theirs(string folder) => s_mounts == null || !Of(s_mounts, folder).Memory;

    /// <summary>A file written in it stays, and the player finds it there.</summary>
    public static bool Keeps(string folder) => s_mounts == null || Of(s_mounts, folder) is { Memory: false, ReadOnly: false };

    private static List<Mount> Mounts(string file)
    {
        try { return Read(File.ReadAllLines(file)); }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { return null; }
    }

    // "1054 977 8:32 /home/me/Downloads /home/me/Downloads ro,nosuid master:1 - ext4 /dev/sdc rw": the fifth is where, the sixth how it
    // was given; after the dash, its kind.
    internal static List<Mount> Read(IEnumerable<string> lines)
    {
        var mounts = new List<Mount>();
        foreach (string line in lines)
        {
            string[] w = line.Split(' ');
            int dash = Array.IndexOf(w, "-");
            if (w.Length > 5 && dash > 5 && dash + 1 < w.Length)
                mounts.Add(new(w[4].Replace("\\040", " "), w[dash + 1] == "tmpfs", Array.IndexOf(w[5].Split(','), "ro") >= 0));
        }
        return mounts;
    }

    /// <summary>What a folder is a part of: the nearest above it (of two at the same place, the last one put there).</summary>
    internal static Mount Of(List<Mount> mounts, string folder)
    {
        var nearest = new Mount("", true, true);
        foreach (var m in mounts)
            if (m.At.Length >= nearest.At.Length && (m.At == "/" || folder == m.At || folder.StartsWith(m.At + "/", StringComparison.Ordinal)))
                nearest = m;
        return nearest;
    }
}
