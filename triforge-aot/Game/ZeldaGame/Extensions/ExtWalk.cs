using System;
using System.Collections.Generic;
using System.Linq;
using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port (modding): the sprites that find their way (Sprite.WalkTo, Behaviors.Hunt): each one's way, followed a step a frame and looked
/// for again as its target moves. Kept with the saved states, as where a sprite goes next depends on it.
/// </summary>
public static class ExtWalk
{
    public enum Result { Walking, Arrived, NoWay }

    private sealed class Walk
    {
        public byte Type;
        public int[] Way = Array.Empty<int>();   // its corners, x and y in turn
        public int At;                           // the one it goes to
        public bool Whole;                       // it ends at the target (else as near as it can)
        public int GoalX, GoalY, Age;
        public int X, Y, Still;                  // where it last got on, and the frames since
    }

    private static readonly Walk[] s_walks = new Walk[ExtSpriteSlots.First + ExtSpriteSlots.Most];

    // So many places looked at a frame: the others keep to the way they have until their turn.
    private const int kLooks = 3000, kLooksEach = 200, kMostLooks = 5000;
    private static int s_frame = -1, s_looks;
    private static readonly List<int> s_way = new();

    /// <summary>Sprite k's speed set along its way to a place, <paramref name="speed"/> in 1/16 pixel a frame.</summary>
    public static Result Steer(int k, int goalX, int goalY, int speed, int reach, Func<int, int, bool> avoids)
    {
        int x = Sprite.Sprite_GetX(k), y = Sprite.Sprite_GetY(k), near = Math.Max(1, speed / 16);
        speed = Math.Clamp(speed, 1, 127);
        var w = s_walks[k] ??= new Walk();
        if (w.Type != sprite_type[k] || Math.Abs(x - w.X) + Math.Abs(y - w.Y) > 32)   // another one, or put elsewhere
        {
            w.Type = sprite_type[k];
            w.Way = Array.Empty<int>();
            w.Still = 0;
        }
        w.Age++;
        if (Math.Abs(x - w.X) + Math.Abs(y - w.Y) >= 2 || w.Way.Length == 0)
            (w.X, w.Y, w.Still) = (x, y, 0);
        else
            w.Still++;
        if (Math.Abs(goalX - x) <= near && Math.Abs(goalY - y) <= near)
        {
            (w.X, w.Y, w.Still) = (x, y, 0);
            return Go(k, goalX - x, goalY - y, speed, Result.Arrived);
        }

        // Looked for again: the target went elsewhere (the farther it is, the less it matters), it is held up, or it has been a while.
        int moved = Math.Abs(goalX - w.GoalX) + Math.Abs(goalY - w.GoalY), far = Math.Abs(goalX - x) + Math.Abs(goalY - y);
        bool held = w.Still > 24 + 48 / speed && !AtEnd(w, x, y, near);
        if (w.Way.Length == 0 || held || moved >= 8 && w.Age >= 8 + (k & 7) + Math.Min(far / 16, 30) + (w.Whole ? 0 : 60) || w.Age >= (w.Whole ? 120 : 240) + (k & 15)
            || moved != 0 && w.Age >= (w.Whole ? 8 : 60) && AtEnd(w, x, y, near))
            Search(k, w, x, y, goalX, goalY, reach, avoids, held);
        if (w.Way.Length == 0)
            return Go(k, 0, 0, speed, Result.NoWay);

        while (w.At + 2 < w.Way.Length && Math.Abs(w.Way[w.At] - x) <= near && Math.Abs(w.Way[w.At + 1] - y) <= near)
            w.At += 2;
        if (AtEnd(w, x, y, near))
            return Go(k, 0, 0, speed, w.Whole ? Result.Walking : Result.NoWay);
        return Go(k, w.Way[w.At] - x, w.Way[w.At + 1] - y, speed, Result.Walking);
    }

    /// <summary>The corners of the way sprite k follows that are still ahead of it (x and y in turn).</summary>
    public static ReadOnlySpan<int> Ahead(int k) => s_walks[k] is { } w && w.Type == sprite_type[k] ? w.Way.AsSpan(w.At) : default;

    /// <summary>Sprite k's way forgotten (another sprite takes the slot).</summary>
    public static void Forget(int k) => s_walks[k] = null;

    /// <summary>The ways followed now, for a state: a walker goes on as it would have.</summary>
    public static List<int[]> Keep()
    {
        List<int[]> kept = null;
        for (int k = 0; k < s_walks.Length; k++)
            if (s_walks[k] is { } w && sprite_state[k] != 0 && w.Type == sprite_type[k])
                (kept ??= new()).Add(new[] { k, w.Type, w.At, w.Whole ? 1 : 0, w.GoalX, w.GoalY, w.Age, w.X, w.Y, w.Still }.Concat(w.Way).ToArray());
        return kept;
    }

    /// <summary>The ways of a state put back; the others are looked for anew.</summary>
    public static void PutBack(List<int[]> kept)
    {
        Array.Clear(s_walks);
        foreach (var v in kept ?? new())
            if (v.Length >= 10 && (uint)v[0] < (uint)s_walks.Length)
                s_walks[v[0]] = new Walk { Type = (byte)v[1], At = v[2], Whole = v[3] != 0, GoalX = v[4], GoalY = v[5], Age = v[6], X = v[7], Y = v[8], Still = v[9], Way = v[10..] };
    }

    private static bool AtEnd(Walk w, int x, int y, int near) =>
        w.At + 2 >= w.Way.Length && w.Way.Length != 0 && Math.Abs(w.Way[^2] - x) <= near && Math.Abs(w.Way[^1] - y) <= near;

    private static void Search(int k, Walk w, int x, int y, int goalX, int goalY, int reach, Func<int, int, bool> avoids, bool careful)
    {
        if (s_frame != frame_counter)
            (s_frame, s_looks) = (frame_counter, 0);
        if (s_looks >= kLooks)
            return;
        var walker = WalkMap.Of(k);
        walker.Avoids = avoids;
        // (held up at a corner: step by step this time)
        w.Whole = WalkMap.Find(walker, x, y, goalX, goalY, reach, s_way, careful, kMostLooks);
        s_looks += kLooksEach + WalkMap.Looked;
        w.Way = s_way.ToArray();
        (w.At, w.Age, w.GoalX, w.GoalY) = (0, 0, goalX, goalY);
        (w.X, w.Y, w.Still) = (x, y, 0);
    }

    private static Result Go(int k, int dx, int dy, int speed, Result result)
    {
        double length = Math.Sqrt((double)dx * dx + (double)dy * dy);
        double part = length == 0 ? 0 : Math.Min(speed, length * 16) / length;   // (no farther than the place)
        sprite_x_vel[k] = (byte)(sbyte)Math.Round(dx * part);
        sprite_y_vel[k] = (byte)(sbyte)Math.Round(dy * part);
        return result;
    }
}
