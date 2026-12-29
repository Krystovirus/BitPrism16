using System;
using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

public static partial class DungBigRoom
{
    /// <summary>
    /// Link is in a joined room, in a place of it shut in its own part: no floor and no door, open or not, leads from there to another part
    /// (a cave of one quarter, joined with rooms it has nothing to do with). <paramref name="left"/> and <paramref name="right"/>: the quarters
    /// it takes across, as the camera's range (the last one's left side). The picture is then the game's own for that place, whatever
    /// the room it is joined with (<see cref="DungeonWideView"/>). From the room's ground as it is now, so it is known before the
    /// first frame of play too, while the screen is still dark.
    /// </summary>
    public static bool ShutPlace(out int left, out int right)
    {
        left = right = 0;
        if (s_defs.Count == 0 || player_is_indoors == 0 || quadrant_fullsize_x != 2)
            return false;
        int cx = link_x_coord + 8, cy = link_y_coord + 12;
        int room = s_active ? LinkPart() : dungeon_room_index;
        if (!s_defs.TryGetValue(room, out var d) || d.w * d.h == 1)
            return false;
        // (asked several times a frame; the ground is looked at again when Link comes into another quarter, and now and then for a wall blown up)
        int key = room << 8 | (cx >> 8 & 1) << 5 | (cy >> 8 & 1) << 4 | frame_counter >> 4;
        if (key != Flood.Key || s_active != Flood.Active)
        {
            Flood.Key = key;
            Flood.Active = s_active;
            Flood.IsShut = Flood.Run(room, d, cx >> 3 & 63, cy + 4 >> 3 & 63);
        }
        if (!Flood.IsShut)
            return false;
        int x0 = cx & ~0x1ff;
        left = x0 + Flood.First * 0x100;
        right = x0 + Flood.Last * 0x100;
        return true;
    }

    // What can be reached from a tile of a room, on foot or through its doors. No state of the game's: all of it comes from the room's ground.
    private static class Flood
    {
        public static int Key = -1, First, Last;   // the quarters reached, across
        public static bool Active, IsShut;
        private static readonly bool[] s_seen = new bool[0x1000];
        private static readonly int[] s_queue = new int[0x1000];
        private static readonly int[] kDX = { 0, 0, -1, 1 }, kDY = { -1, 1, 0, 0 };

        // A wall of a room (TileDetect_ExecuteInner's), a door the game holds shut, a door's passage, the way outdoors.
        private static bool IsWall(byte a) => a is 1 or 2 or 3 or 0x26 or 0x43;
        private static bool IsShutDoor(byte a) => a >= 0xf0;
        private static bool IsDoor(byte a) => a >= 0xf0 || a is >= 0x80 and < 0x90;
        private const byte kOutdoors = 0x8e;
        private const int kDoorDepth = 14, kDoorFloor = 4;   // the walls between two doors face to face; a door's own depth

        public static bool Run(int room, (int head, int w, int h) d, int tx, int ty)
        {
            int part = s_active ? PartIndex(room) : -1;
            byte At(int x, int y) => part < 0 || room == s_cur ? g_ram[0x12000 + y * 64 + x] : s_ram[part][0x12000 + y * 64 + x];
            // does another part begin past this room's side?
            int col = (room & 15) - (d.head & 15), row = (room >> 4 & 15) - (d.head >> 4 & 15);
            bool LeadsOn(int dir) => dir switch { 0 => row > 0, 1 => row < d.h - 1, 2 => col > 0, _ => col < d.w - 1 };

            if (!Nearest(At, ref tx, ref ty))
                return false;
            Array.Clear(s_seen);
            int n = 0, got = 0;
            First = 1;
            Last = 0;
            void Reach(int x, int y)
            {
                if (s_seen[y * 64 + x]) return;
                s_seen[y * 64 + x] = true;
                s_queue[n++] = y * 64 + x;
            }
            Reach(tx, ty);
            while (got < n)
            {
                int x = s_queue[got] & 63, y = s_queue[got++] >> 6;
                byte a = At(x, y);
                First = Math.Min(First, x >> 5);
                Last = Math.Max(Last, x >> 5);
                for (int dir = 0; dir < 4; dir++)
                {
                    int nx = x + kDX[dir], ny = y + kDY[dir];
                    if (((nx | ny) & ~63) != 0)
                    {
                        if (a != kOutdoors && LeadsOn(dir))
                            return false;
                        continue;
                    }
                    if (!IsWall(At(nx, ny)))
                        Reach(nx, ny);
                    else if (IsShutDoor(a) && FloorBehind(At, x, y, dir))
                    {
                        // through a door held shut: to the one it faces, or out of the room
                        int k = 0;
                        while (k < kDoorDepth && ((nx | ny) & ~63) == 0 && IsWall(At(nx, ny)))
                            (nx, ny, k) = (nx + kDX[dir], ny + kDY[dir], k + 1);
                        if (((nx | ny) & ~63) != 0)
                        {
                            if (LeadsOn(dir))
                                return false;
                        }
                        else if (k < kDoorDepth && IsDoor(At(nx, ny)))
                            Reach(nx, ny);
                    }
                }
            }
            return true;
        }

        // The side a door is come from: floor right behind it.
        private static bool FloorBehind(Func<int, int, byte> at, int x, int y, int dir)
        {
            for (int k = 1; k <= kDoorFloor; k++)
            {
                int bx = x - kDX[dir] * k, by = y - kDY[dir] * k;
                if (((bx | by) & ~63) != 0)
                    return false;
                byte a = at(bx, by);
                if (!IsWall(a) && !IsShutDoor(a))
                    return true;
            }
            return false;
        }

        // The floor under Link's feet, or right beside him (he leans over a wall in a doorway, on a ledge).
        private static bool Nearest(Func<int, int, byte> at, ref int tx, ref int ty)
        {
            for (int r = 0; r <= 3; r++)
                for (int y = Math.Max(ty - r, 0); y <= Math.Min(ty + r, 63); y++)
                    for (int x = Math.Max(tx - r, 0); x <= Math.Min(tx + r, 63); x++)
                        if (Math.Max(Math.Abs(x - tx), Math.Abs(y - ty)) == r && !IsWall(at(x, y)))
                        {
                            (tx, ty) = (x, y);
                            return true;
                        }
            return false;
        }
    }
}
