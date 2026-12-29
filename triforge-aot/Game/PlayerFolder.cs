using System;
using System.IO;

namespace Triforge;

/// <summary>
/// Where Triforge keeps the player's files (Profiles\, LauncherData\, the logs), from the folder the game is in. The
/// game's own folder whenever it may write there (a portable copy, the Windows setup's folder, the Android app's):
/// everything stays together. Else the player's own folder of the system, "Triforge" in it:
///   Windows: %LOCALAPPDATA%\Triforge (the game put in Program Files);
///   macOS:   ~/Library/Application Support/Triforge (always for Triforge.app: an app's inside is never written to);
///   Linux:   ~/.local/share/Triforge (a Flatpak, a system-wide copy; for a Flatpak the system answers its own folder,
///            ~/.var/app/io.github.lejiww.triforge/data/Triforge). An AppImage unpacked has the same place as the AppImage: unpacked
///            for one run, it is in /tmp, lost when the computer restarts, the player's files with it; for good, the next version replaces it.
/// The same file is built into the game and the launcher (which does not reference it): both find the same place.
/// </summary>
internal static class PlayerFolder
{
    public static string For(string game)
    {
        game = Path.GetFullPath(game);
        if (!InsideApp(game) && !IsUnpackedImage(game) && MayWrite(game))
            return game;
        string own = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData, Environment.SpecialFolderOption.Create);
        if (string.IsNullOrEmpty(own))
            return game;
        string folder = Path.Combine(own, "Triforge");
        Directory.CreateDirectory(folder);
        return folder;
    }

    // macOS: .../Triforge.app/Contents/...
    private static bool InsideApp(string folder) =>
        OperatingSystem.IsMacOS() && folder.Contains(".app/Contents/", StringComparison.OrdinalIgnoreCase);

    // Linux: an AppImage's folder on the disk, unpacked by hand (squashfs-root) or for one run (/tmp/appimage_extracted_...). One
    // unpacked for good whose player already has files in it (up to 1.0.9) keeps them there.
    private static bool IsUnpackedImage(string game)
    {
        const string inside = "/usr/lib/triforge";
        string folder = Path.TrimEndingDirectorySeparator(game);
        if (!OperatingSystem.IsLinux() || !folder.EndsWith(inside, StringComparison.Ordinal) || !File.Exists(folder[..^inside.Length] + "/AppRun"))
            return false;
        return IsForOneRun(folder) || !Directory.Exists(Path.Combine(folder, "Profiles")) && !Directory.Exists(Path.Combine(folder, "LauncherData"));
    }

    /// <summary>Linux: that folder is in an AppImage its system could not open, unpacked for this run only (--appimage-extract-and-run).</summary>
    public static bool IsForOneRun(string folder) => OperatingSystem.IsLinux() && folder.Contains("/appimage_extracted_", StringComparison.Ordinal);

    private static bool MayWrite(string folder)
    {
        string probe = Path.Combine(folder, $".write-{Environment.ProcessId}-{Guid.NewGuid():N}");
        try
        {
            using (new FileStream(probe, FileMode.CreateNew, FileAccess.Write, FileShare.None, 1, FileOptions.DeleteOnClose)) { }
            return true;
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { return false; }
    }
}
