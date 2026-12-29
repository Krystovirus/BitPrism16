using System.Collections.Generic;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port addition: what a rule that follows the play over time has seen so far (a boss fought without being hurt, the revenge of
/// the chickens: the game's achievements), as a few numbers. Kept in the states (<see cref="PortState"/>): one loaded brings them
/// back as they were then, with the rest of the game.
/// </summary>
public static class PlayWatches
{
    private static Dictionary<string, int[]> s_seen = new();

    /// <summary>What that rule has seen, or null while it follows nothing. Asked again each time: a state loaded puts others in its place.</summary>
    public static int[] Find(string rule) => s_seen.GetValueOrDefault(rule);

    /// <summary>The rule begins to follow: its numbers, all 0.</summary>
    public static int[] Begin(string rule, int numbers) => s_seen[rule] = new int[numbers];

    /// <summary>It follows nothing any more.</summary>
    public static void End(string rule) => s_seen.Remove(rule);

    /// <summary>All of them, for a state written in a file.</summary>
    public static Dictionary<string, int[]> Keep() => s_seen.Count == 0 ? null : new(s_seen);

    /// <summary>Those of a state; null (one of a version that did not keep them): each begins again from there.</summary>
    public static void Put(Dictionary<string, int[]> kept) => s_seen = kept ?? new();
}
