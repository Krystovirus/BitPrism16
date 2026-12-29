using System;
using System.Collections.Generic;
using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port (modding): where a sprite can walk, and the way from one place to another. It asks the game's own questions
/// (Sprite_CheckTileProperty: the points a sprite of its size looks at the ground with, each way it goes), without what the game does on
/// the way (falls, hurts, sprites taken away), so a way found is one the game lets the sprite walk. Integers only, and nothing kept
/// from one search to the next: the same on every PC.
/// </summary>
public static class WalkMap
{
    /// <summary>What decides where a sprite walks (its place is the top left of its 16 x 16 body, as everywhere).</summary>
    public struct Walker
    {
        public int Floor;
        public int Points;          // the set of points it looks with (sprite_flags >> 4)
        public bool OnePoint;       // one point only (a small thing)
        public bool Simplified;     // the simplified floor kinds
        public bool OwnLayer;       // its own layer only, in rooms with two
        public bool Swims;          // water does not stop it
        public bool Flies;          // nor do pits
        public bool OnlySwims;      // it stays in the water
        public bool Sees;           // walls only: what a look or a shot goes through (pits, water) does not stop it
        public Func<int, int, bool> Avoids;   // a mod's: places it keeps out of (its body's middle)
    }

    // A search looks no farther than this from where it starts, in steps of 8 pixels.
    public const int kStep = 8, kMostReach = 1024;

    private const int kUp = 0, kDown = 1, kLeft = 2, kRight = 3, kStand = 4;

    /// <summary>Sprite k as it is now.</summary>
    public static Walker Of(int k)
    {
        byte type = sprite_type[k];
        bool water = (sprite_flags5[k] & 0x40) != 0;
        return new Walker
        {
            Floor = sprite_floor[k], Points = sprite_flags[k] >> 4, OnePoint = (sprite_flags2[k] & 0x20) != 0,
            Simplified = (sprite_defl_bits[k] & 8) != 0, OwnLayer = (sprite_flags4[k] & 0x80) != 0,
            Swims = GameHost.Enemies.Wades(k) || water && type is 0xd2 or 0x8a,
            Flies = GameHost.Enemies.Flies(k),
            OnlySwims = water && type is 0xe3 or 0x8c or 0x9a or 0x81,
        };
    }

    // ---- The ground ----

    // The place the ground is asked for (the room, the area, the world), so that a way never leaves it.
    private readonly struct Bounds
    {
        private readonly int _left, _top, _width, _height;
        private readonly bool _big;

        public Bounds(int x, int y)
        {
            _big = player_is_indoors != 0 && DungBigRoom.Active;
            if (player_is_indoors != 0)
                (_left, _top, _width, _height) = (x + 8 & ~0x1ff, y + 8 & ~0x1ff, 0x200, 0x200);
            else if (OpenWorld.Active)
                (_left, _top, _width, _height) = (0, 0, 0x1000, 0x1000);
            else
                (_left, _top, _width, _height) = (sprcoll_x_base, sprcoll_y_base, sprcoll_x_size, sprcoll_y_size);
        }

        public bool Has(int x, int y) => _big ? DungBigRoom.Inside(x, y) : (uint)(x - _left) < (uint)_width && (uint)(y - _top) < (uint)_height;
    }

    private static bool Stops(in Walker w, in Bounds bounds, int px, int py)
    {
        if (!bounds.Has(px, py))
            return true;
        if (w.OwnLayer || player_is_indoors == 0 || dung_hdr_collision == 0)
            return Stops(w, w.Floor, px, py);
        return Stops(w, 1, px, py) || dung_hdr_collision != 4 && Stops(w, 0, px, py);
    }

    private static bool Stops(in Walker w, int floor, int px, int py)
    {
        ushort x = (ushort)px, y = (ushort)py;
        byte b = Ground(floor, ref x, y);
        bool slope = b is >= 0x10 and < 0x14;
        if ((w.Sees || w.Flies) && b is (8 or 9 or 0x20))
            return false;
        if (w.OnlySwims)
            return b is not (8 or 9);
        if (b is 8 or 9)
            return !w.Swims;   // (the game's walkers go in and drown)
        if (b == 0x20)
            return true;       // a pit
        if (w.Simplified ? Sprite.kSprite_SimplifiedTileAttr[b] is 0 or 4 : Sprite.kSprite_Func5_Tab3[b] == 0)
            return false;
        return !slope || Sprite.Entity_CheckSlopedTileCollision(x, y);
    }

    // What the ground is there, asked once for each 8-pixel tile of a search (outdoors it is a long question).
    private static byte Ground(int floor, ref ushort x, ushort y)
    {
        int tx = (x >> 3) - s_groundX, ty = (y >> 3) - s_groundY;
        if ((uint)tx >= (uint)s_groundSide || (uint)ty >= (uint)s_groundSide)
            return Sprite.GetTileAttribute(floor, ref x, y);
        ref ushort kept = ref s_ground[ty * s_groundSide + tx];
        int shift = floor >= 1 ? 8 : 0;
        ref byte known = ref s_groundKnown[ty * s_groundSide + tx];
        if ((known & 1 << shift / 8) == 0)
        {
            known |= (byte)(1 << shift / 8);
            ushort ax = x;
            kept |= (ushort)(Sprite.GetTileAttribute(floor, ref ax, y) << shift);
        }
        if (player_is_indoors == 0)
            x >>= 3;   // (as GetTileAttribute leaves it)
        return sprite_tiletype = (byte)(kept >> shift);
    }

    private static int s_groundX, s_groundY, s_groundSide;
    private static ushort[] s_ground = Array.Empty<ushort>();
    private static byte[] s_groundKnown = Array.Empty<byte>();

    // At this place, is it stopped the way it goes (or by what is under its feet)?
    private static bool Stops(in Walker w, in Bounds bounds, int x, int y, int way)
    {
        int point = way == kStand ? 0x68 >> 1 : w.OnePoint ? 0x6a >> 1 : (w.Points & 0xf) * 4 + way;
        return Stops(w, bounds, x + Sprite.kSprite_Func5_X[point], y + Sprite.kSprite_Func5_Y[point]);
    }

    /// <summary>It can go straight from one place to the other.</summary>
    public static bool IsClear(in Walker w, int x0, int y0, int x1, int y1)
    {
        byte kept = sprite_tiletype;
        bool clear = IsClear(w, new Bounds(x0, y0), x0, y0, x1, y1);
        sprite_tiletype = kept;
        return clear;
    }

    /// <summary>It can stand there, looking any way.</summary>
    public static bool CanStand(in Walker w, int x, int y)
    {
        byte kept = sprite_tiletype;
        var bounds = new Bounds(x, y);
        bool can = true;
        for (int way = kUp; can && way <= kStand; way++)
            can = !Stops(w, bounds, x, y, way);
        sprite_tiletype = kept;
        return can && w.Avoids?.Invoke(x + 8, y + 8) != true;
    }

    private static bool IsClear(in Walker w, in Bounds bounds, int x0, int y0, int x1, int y1)
    {
        int dx = x1 - x0, dy = y1 - y0, steps = (Math.Max(Math.Abs(dx), Math.Abs(dy)) + 3) / 4;
        for (int i = 1; i <= steps; i++)
        {
            int x = x0 + dx * i / steps, y = y0 + dy * i / steps;
            if (dy != 0 && Stops(w, bounds, x, y, dy < 0 ? kUp : kDown) || dx != 0 && Stops(w, bounds, x, y, dx < 0 ? kLeft : kRight)
                || Stops(w, bounds, x, y, kStand) || w.Avoids?.Invoke(x + 8, y + 8) == true)
                return false;
        }
        return true;
    }

    // ---- The search (A*) ----

    /// <summary>How many places the last search went through: what it cost.</summary>
    public static int Looked { get; private set; }

    // One search's own places: a square of steps around where it starts.
    private static int s_side, s_left, s_top;
    private static int[] s_cost = Array.Empty<int>(), s_from = Array.Empty<int>();
    private static ushort[] s_known = Array.Empty<ushort>();   // by way: known (low byte), stopped (high byte)
    private static readonly PriorityQueue<int, long> s_open = new();

    private static readonly int[] kX = { 0, 0, -1, 1, -1, 1, -1, 1 }, kY = { -1, 1, 0, 0, -1, -1, 1, 1 };

    private static bool StopsAt(in Walker w, in Bounds bounds, int node, int way)
    {
        int bit = 1 << way;
        if ((s_known[node] & bit) == 0)
        {
            int x = s_left + node % s_side * kStep, y = s_top + node / s_side * kStep;
            bool stops = way == 5 ? w.Avoids(x + 8, y + 8) : Stops(w, bounds, x, y, way);
            s_known[node] |= (ushort)(bit | (stops ? bit << 8 : 0));
        }
        return (s_known[node] >> 8 & bit) != 0;
    }

    // From a place to the one beside it: the points it looks with that way are free at both.
    private static bool CanStep(in Walker w, in Bounds bounds, int from, int to, int way) =>
        !StopsAt(w, bounds, from, way) && CanBe(w, bounds, to, way);

    private static bool CanBe(in Walker w, in Bounds bounds, int node, int way) =>
        !StopsAt(w, bounds, node, way) && !StopsAt(w, bounds, node, kStand) && (w.Avoids == null || !StopsAt(w, bounds, node, 5));

    private static int Distance(int dx, int dy)
    {
        (dx, dy) = (Math.Abs(dx), Math.Abs(dy));
        return 10 * Math.Max(dx, dy) + 4 * Math.Min(dx, dy);
    }

    /// <summary>
    /// The way from one place to another: its corners in <paramref name="way"/> (x and y in turn, the start left out). False when there is
    /// none within <paramref name="reach"/> pixels: the way then goes as near as it can. <paramref name="everyStep"/>: each step of 8
    /// pixels, not the corners only. <paramref name="most"/>: it gives up after that many places looked at, as if there were none.
    /// </summary>
    public static bool Find(in Walker w, int x0, int y0, int x1, int y1, int reach, List<int> way, bool everyStep = false, int most = int.MaxValue)
    {
        way.Clear();
        Looked = 0;
        byte kept = sprite_tiletype;
        var bounds = new Bounds(x0, y0);
        try
        {
            if (!everyStep && IsClear(w, bounds, x0, y0, x1, y1))
            {
                way.Add(x1);
                way.Add(y1);
                return true;
            }
            int half = Math.Clamp(reach, 64, kMostReach) / kStep;
            s_side = half * 2 + 1;
            (s_left, s_top) = ((x0 & -kStep) - half * kStep, (y0 & -kStep) - half * kStep);
            int nodes = s_side * s_side;
            if (s_cost.Length < nodes)
                (s_cost, s_from, s_known) = (new int[nodes], new int[nodes], new ushort[nodes]);
            Array.Fill(s_cost, int.MaxValue, 0, nodes);
            Array.Clear(s_known, 0, nodes);
            s_open.Clear();
            // (and what its points see past the edges)
            (s_groundX, s_groundY, s_groundSide) = ((s_left >> 3) - 6, (s_top >> 3) - 6, s_side + 12);
            if (s_ground.Length < s_groundSide * s_groundSide)
                (s_ground, s_groundKnown) = (new ushort[s_groundSide * s_groundSide], new byte[s_groundSide * s_groundSide]);
            Array.Clear(s_ground);
            Array.Clear(s_groundKnown);

            int goalX = Math.Clamp((x1 - s_left + kStep / 2) / kStep, 0, s_side - 1), goalY = Math.Clamp((y1 - s_top + kStep / 2) / kStep, 0, s_side - 1);
            int goal = goalY * s_side + goalX;
            // It starts from the steps around it that it can go to straight on, the nearest when none is (it stands in a wall's edge).
            long order = 0;
            int first = half * s_side + half;
            bool begun = false;
            for (int i = 0; i < 4; i++)
                begun |= Begin(first + (i & 1) + (i >> 1) * s_side, false, w, bounds);
            if (!begun)
                Begin((y0 - s_top + kStep / 2) / kStep * s_side + (x0 - s_left + kStep / 2) / kStep, true, w, bounds);

            int best = -1, bestLeft = int.MaxValue;
            while (Looked < most && s_open.TryDequeue(out int node, out _))
            {
                Looked++;
                int nx = node % s_side, ny = node / s_side, cost = s_cost[node];
                int left = Distance(nx - goalX, ny - goalY);
                if (left < bestLeft)
                    (best, bestLeft) = (node, left);
                if (node == goal)
                    break;
                for (int d = 0; d < 8; d++)
                {
                    int tx = nx + kX[d], ty = ny + kY[d];
                    if ((uint)tx >= (uint)s_side || (uint)ty >= (uint)s_side)
                        continue;
                    int to = ty * s_side + tx, total = cost + (d < 4 ? 10 : 14);
                    if (s_cost[to] <= total)
                        continue;
                    if (d < 4 ? !CanStep(w, bounds, node, to, d) : !CanTurn(w, bounds, node, to, nx, ny, tx, ty))
                        continue;
                    s_cost[to] = total;
                    s_from[to] = node;
                    s_open.Enqueue(to, (long)(total + Distance(tx - goalX, ty - goalY)) << 32 | order++);
                }
            }
            if (best < 0)
                return false;

            // Back from its end, then the corners only: each time the farthest place it can go to straight on.
            var steps = new List<(int X, int Y)>();
            for (int node = best; node != -1; node = s_from[node])
                steps.Add((s_left + node % s_side * kStep, s_top + node / s_side * kStep));
            steps.Reverse();
            var (endX, endY) = steps[^1];
            bool whole = best == goal && Math.Abs(endX - x1) <= kStep && Math.Abs(endY - y1) <= kStep;
            if (whole && IsClear(w, bounds, endX, endY, x1, y1))
                steps.Add((x1, y1));
            int at = 0, x = x0, y = y0;
            while (at < steps.Count)
            {
                int to = at;
                if (!everyStep)
                    // (a way is a few hundred steps at most; looked at by halves, it is a few looks a corner)
                    for (int jump = steps.Count - 1 - at; jump > 0; jump /= 2)
                        while (to + jump < steps.Count && IsClear(w, bounds, x, y, steps[to + jump].X, steps[to + jump].Y))
                            to += jump;
                (x, y) = steps[to];
                way.Add(x);
                way.Add(y);
                at = to + 1;
            }
            return whole;

            bool Begin(int node, bool anyway, in Walker walker, in Bounds place)
            {
                int bx = s_left + node % s_side * kStep, by = s_top + node / s_side * kStep;
                if (!anyway && !IsClear(walker, place, x0, y0, bx, by))
                    return false;
                s_cost[node] = (Math.Abs(bx - x0) + Math.Abs(by - y0)) * 10 / kStep;
                s_from[node] = -1;
                s_open.Enqueue(node, (long)(s_cost[node] + Distance(node % s_side - goalX, node / s_side - goalY)) << 32 | order++);
                return true;
            }
        }
        finally
        {
            sprite_tiletype = kept;
            s_groundSide = 0;
        }
    }

    // Aslant: both ways at once, and around neither side a corner.
    private static bool CanTurn(in Walker w, in Bounds bounds, int node, int to, int nx, int ny, int tx, int ty)
    {
        int across = tx < nx ? kLeft : kRight, along = ty < ny ? kUp : kDown;
        int beside = ny * s_side + tx, ahead = ty * s_side + nx;
        return CanStep(w, bounds, node, beside, across) && CanStep(w, bounds, node, ahead, along)
            && CanBe(w, bounds, to, across) && CanBe(w, bounds, to, along);
    }
}
