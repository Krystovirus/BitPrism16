namespace Triforge.ZeldaGame;

/// <summary>
/// Port (modding): the game's songs are in three sets, one in the sound chip's memory at a time: the overworld's (tracks
/// 0x01-0x0F), the rooms' (0x10-0x1F) and the ending's (0x20-0x22). The game loads the set of the place; a track of another one
/// gives silence. When a mod asks for such a track its set is loaded, and the place's own comes back with the next track the game
/// asks for. Nothing here changes a game without a mod's music.
/// </summary>
public static partial class Audio
{
    private const int kSongTable = 0xD000, kLastTrack = 0x22;   // (where each song begins in the chip's memory, by its number)

    /// <summary>The track a mod asked for (0: the game asked for another one since).</summary>
    internal static byte ModsTrack;

    // The set loaded, from the chip's memory (a state brings its own back): the table has the address of the set's first track only.
    private static int LoadedSongs()
    {
        var ram = ZeldaRtl.Env.player.Ram;
        bool Has(int track) => (ram[kSongTable + track * 2 - 2] | ram[kSongTable + track * 2 - 1]) != 0;
        return Has(0x01) ? 0 : Has(0x10) ? 1 : 2;
    }

    // Before a track goes to the chip (ZeldaPlayMsuAudioTrack; a music pack's needs no song).
    private static void LoadSongsOf(byte track)
    {
        if (track is 0 or > kLastTrack)
            return;   // (a command: volume, fade out)
        if (track != ModsTrack)
            ModsTrack = 0;
        int wanted = track < 0x10 ? 0 : track < 0x20 ? 1 : 2, loaded = LoadedSongs();
        // (the game's own: only after a mod's track left another set than the place's)
        if (wanted == loaded || ModsTrack == 0 && loaded == (Ram.flag_which_music_type != 0 ? 1 : 0))
            return;
        if (wanted == 0)
            Misc.LoadOverworldSongs();
        else if (wanted == 1)
            Misc.LoadDungeonSongs();
        else
            Misc.LoadCreditsSongs();
    }
}
