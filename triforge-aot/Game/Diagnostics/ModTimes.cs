using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Reflection;

namespace Triforge.Diagnostics;

/// <summary>
/// What the mods' code takes, each apart, while a benchmark measures it: their events' handlers, what they draw over the game,
/// their sprites. A call made within another's is only the inner one's. Off: a test of a static flag at each call.
/// </summary>
internal static class ModTimes
{
    private sealed class Cell { public long Ticks; }

    private static readonly Dictionary<object, Cell> s_of = new(ReferenceEqualityComparer.Instance);   // a handler, a sprite's type
    private static readonly Dictionary<Assembly, Cell> s_cells = new();
    private static readonly Stack<Cell> s_in = new();
    private static long s_since;
    private static int s_thread;

    /// <summary>They are measured now.</summary>
    public static bool On { get; private set; }

    public static void Start()
    {
        Stop();
        (s_thread, On) = (Environment.CurrentManagedThreadId, true);
    }

    public static void Stop()
    {
        On = false;
        s_of.Clear();
        s_cells.Clear();
        s_in.Clear();
    }

    /// <summary>That code is about to be called: a delegate, or an object of a mod's own type. Then <see cref="Leave"/>, when <see cref="On"/> was so.</summary>
    public static void Enter(object code)
    {
        if (!On || Environment.CurrentManagedThreadId != s_thread)
            return;
        if (!s_of.TryGetValue(code, out var cell))
        {
            var assembly = code is Delegate d ? d.Method.Module.Assembly : code.GetType().Assembly;
            if (!s_cells.TryGetValue(assembly, out cell))
                s_cells[assembly] = cell = new Cell();
            s_of[code] = cell;
        }
        long now = Stopwatch.GetTimestamp();
        if (s_in.TryPeek(out var outer))
            outer.Ticks += now - s_since;
        s_in.Push(cell);
        s_since = now;
    }

    public static void Leave()
    {
        if (!On || Environment.CurrentManagedThreadId != s_thread || !s_in.TryPop(out var cell))
            return;
        long now = Stopwatch.GetTimestamp();
        cell.Ticks += now - s_since;
        s_since = now;
    }

    /// <summary>What each took since the last time it was asked.</summary>
    public static IEnumerable<(Assembly Of, long Ticks)> Take()
    {
        foreach (var (of, cell) in s_cells)
            if (cell.Ticks != 0)
            {
                yield return (of, cell.Ticks);
                cell.Ticks = 0;
            }
    }
}
