using System;
using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port customisation, the open world (<see cref="OpenWorld"/>): a few borders between two areas are walls for the
/// view (<see cref="s_pyramidWalls"/>, <see cref="s_castleWalls"/>), while Link is on one side of them: what shows there
/// from that side does not meet what is across (the pyramid's sky beside the wood north of it). Link goes on as always; only
/// the picture stays on his side of such a border, and swings around its end with him.
/// <para>
/// How far the picture is from where the game's camera would show it (<see cref="s_x"/>, <see cref="s_y"/>) depends on where
/// Link is and nothing else (<see cref="Around"/>), without jumps; it follows that on a spring, a little ahead of Link.
/// The camera the game moves with Link is kept beside the one that shows (<see cref="Undo"/>, <see cref="Apply"/>): away
/// from such a border the two are the same.
/// </para>
/// </summary>
public static class OwWalls
{
    private const int kCells = 8, kCell = 512, kViewHeight = 0xe2;
    private const int kLinkWidth = 16, kLinkHeight = 24;
    // The game's camera shows Link's middle this far below the picture's top edge (and in the middle across).
    private const int kAbove = 106;
    // Link this far out of the picture was put elsewhere: the view goes there at once. As far as that in one frame, so was
    // the game's camera.
    private const int kElsewhere = 48, kJump = 8;

    // The spring: how stiff, the most its speed changes in a frame, its highest speed (all in pixels of the game).
    private const float kStiff = 0.11f, kSpeedUp = 0.18f, kFastest = 4.5f;
    // Link's own speed, evened out, and how many frames ahead of him the picture looks.
    private const float kEven = 0.06f, kAhead = 15;
    // The picture's place has Link this far inside; where he gets nearer than kHurry to its edge it goes up to three times as fast.
    private const int kInsideX = 30, kInsideY = 40, kHurry = 45, kNearest = 10;
    // It rounds a border's end from this far away.
    private const float kRounds = 30;

    // The world the walls are of; the wall east and south of each cell.
    private static int s_world = -1;
    private static bool s_isOnPyramid, s_isAtCastle;
    private static readonly bool[] s_east = new bool[64], s_south = new bool[64];

    private static bool s_isPlaced;                          // the view was placed the frame before
    private static float s_x, s_y, s_speedX, s_speedY;       // the picture from the game's own, and how fast that changes
    private static int s_linkX, s_linkY, s_gameX, s_gameY;   // the frame before
    private static float s_walkX, s_walkY;
    private static int s_movedX, s_movedY, s_leftX, s_leftY; // what the picture was moved by, and the camera after it
    private static int s_half, s_below;                      // half the picture's width; how far it goes below its middle (the 240-line one: 16 rows more)

    /// <summary>The world's map was built again.</summary>
    public static void Forget()
    {
        s_world = -1;
        s_isPlaced = false;
    }

    /// <summary>Before the game moves its camera: the camera without the walls.</summary>
    public static void Undo()
    {
        // (a camera that is no longer near where it was left was set anew: a flute's drop, a mod's scene)
        if ((s_movedX != 0 || s_movedY != 0) && Math.Abs(BG2HOFS_copy2 - s_leftX) + Math.Abs(BG2VOFS_copy2 - s_leftY) <= kElsewhere)
            Move(-s_movedX, -s_movedY);
        s_movedX = s_movedY = 0;
    }

    /// <summary>
    /// The game does its own with the camera (a transition, a door that remembers it): it finds it where it would be without
    /// the walls, and the picture starts anew after.
    /// </summary>
    public static void GiveBack()
    {
        Undo();
        s_isPlaced = false;
    }

    /// <summary>Something that remembers the game's camera or puts it back while the picture stays where it is.</summary>
    public static void Without(Action act)
    {
        var (movedX, movedY) = (s_movedX, s_movedY);
        Undo();
        act();
        if (movedX != 0 || movedY != 0)
            Shift(movedX, movedY);
    }

    private static void Shift(int dx, int dy)
    {
        (s_movedX, s_movedY) = (dx, dy);
        Move(dx, dy);
        (s_leftX, s_leftY) = (BG2HOFS_copy2, BG2VOFS_copy2);
    }

    /// <summary>The place Link comes out at was just loaded, the screen still dark: the picture is where it belongs from the first frame seen.</summary>
    public static void ApplyAtLoad()
    {
        s_isPlaced = false;
        Apply();
    }

    /// <summary>
    /// After the game moved its camera inside the bounds of <see cref="OpenWorld.SetCameraBounds"/>: the picture it would show
    /// brought to Link's side of the walls. The bounds are then the picture's own, so the wide picture has all it needs.
    /// </summary>
    /// <param name="again">A second time in a frame: the view goes no further.</param>
    public static void Apply(bool again = false)
    {
        int area = overworld_area_index, world = area & 0x40;
        bool isPyramids = area == OwBorders.kPyramid && !ParallelWorlds.On;   // (its other world has rain there, no sky)
        bool isOnPyramid = isPyramids && link_x_coord + kLinkWidth / 2 is >= kPyramidLeft and < kPyramidRight;
        if (isPyramids)
        {
            OwBorders.ShowSky(isOnPyramid);
            OwOverlay.ShowSky(isOnPyramid || OwLayout.Custom);
        }
        if (s_world != world)
            s_isPlaced = false;
        bool isAtCastle = area == OwBorders.kCastle;
        if (s_world != world || s_isOnPyramid != isOnPyramid || s_isAtCastle != isAtCastle)
            FindWalls(world, isOnPyramid, isAtCastle);
        var ppu = Config.Instance.WideCamera ? ZeldaRtl.Env.ppu : null;
        int e = ppu?.ownLeftRight ?? 0, more = ppu?.ownBottomMax ?? 0;
        int width = 0x100 + 2 * e, height = kViewHeight + more;
        int left = U16(0x604), right = U16(0x606) + 0x100, top = U16(0x600), bottom = U16(0x602) + kViewHeight;
        // Wider than an area: no view would do.
        if (width > kCell || right - left < width)
        {
            s_isPlaced = false;
            return;
        }
        if (s_half != width / 2 || s_below != height - kAbove)
            (s_half, s_below, s_isPlaced) = (width / 2, height - kAbove, false);
        // (as ZeldaRtl.ComputeSideSpace shows it: the columns and the rows a side lacks come from the other)
        int x = Math.Clamp(BG2HOFS_copy2 - e, left, right - width), y = Math.Min(BG2VOFS_copy2, bottom - height);
        // (a camera a mod leads: the point it looks at in his place)
        int linkX = (ExtCamera.Active ? ExtCamera.X : link_x_coord) + kLinkWidth / 2, linkY = (ExtCamera.Active ? ExtCamera.Y : link_y_coord) + kLinkHeight / 2;
        // The game's camera put elsewhere, by a bound that came or went: the picture stays and follows.
        if (s_isPlaced && Math.Abs(x - s_gameX) + Math.Abs(y - s_gameY) > kJump)
            (s_x, s_y) = (s_x + s_gameX - x, s_y + s_gameY - y);
        if (!s_isPlaced || !HasLink(x + (int)s_x, y + (int)s_y, width) || !IsLike(area, x + s_x, y + s_y))
        {
            (s_x, s_y) = Place(x, y, linkX, linkY, 0, 0);
            (s_speedX, s_speedY, s_walkX, s_walkY, s_isPlaced) = (0, 0, 0, 0, true);
        }
        else if (!again)
        {
            s_walkX += (linkX - s_linkX - s_walkX) * kEven;
            s_walkY += (linkY - s_linkY - s_walkY) * kEven;
            Follow(x, y, linkX, linkY);
        }
        (s_linkX, s_linkY, s_gameX, s_gameY) = (linkX, linkY, x, y);

        int viewX = x + (int)MathF.Round(s_x), viewY = y + (int)MathF.Round(s_y);
        if (viewX == x && viewY == y)
            return;
        int toX = Math.Clamp(BG2HOFS_copy2, viewX, viewX + 2 * e), toY = Math.Clamp(BG2VOFS_copy2, viewY, viewY + more);
        Shift(toX - BG2HOFS_copy2, toY - BG2VOFS_copy2);
        SetU16(0x600, viewY);
        SetU16(0x602, viewY + more);
        SetU16(0x604, viewX);
        SetU16(0x606, viewX + width - 0x100);
        return;

        // Where the picture belongs for Link (aheadX, aheadY) further, from the game's own.
        (float X, float Y) Place(int x, int y, int linkX, int linkY, float aheadX, float aheadY)
        {
            float atX = linkX + aheadX, atY = linkY + aheadY;
            var (toX, toY) = Around(atX, atY);
            if (toX == atX && toY == atY)
                return (0, 0);
            // (as the game's camera, inside the bounds)
            float minX = left + s_half, maxX = right - s_half, minY = top + kAbove, maxY = bottom - s_below;
            float moveX = Math.Clamp(toX, minX, maxX) - Math.Clamp(atX, minX, maxX), moveY = Math.Clamp(toY, minY, maxY) - Math.Clamp(atY, minY, maxY);
            // The game's camera may have Link beside its middle (it keeps what an exit gave it). Near a wall it cannot stay so.
            float much = Smooth(0, 40, Length(toX - atX, toY - atY));
            return (moveX + (Math.Clamp(linkX, minX, maxX) - x - s_half) * much, moveY + (Math.Clamp(linkY, minY, maxY) - y - kAbove) * much);
        }

        void Follow(int x, int y, int linkX, int linkY)
        {
            var (goalX, goalY) = Place(x, y, linkX, linkY, s_walkX * kAhead, s_walkY * kAhead);
            // At rest beside the game's own: nothing to do.
            if (goalX == 0 && goalY == 0 && Math.Abs(s_x) + Math.Abs(s_y) < 0.5f && Math.Abs(s_speedX) + Math.Abs(s_speedY) < 0.1f)
            {
                s_x = s_y = s_speedX = s_speedY = 0;
                return;
            }
            // From here on the picture's middle in the world (where Link's middle is in the game's own).
            float midX = x + s_half, midY = y + kAbove;
            var (fromX, fromY) = Inside(midX + s_x, midY + s_y);
            goalX = Math.Clamp(midX + goalX, linkX - s_half + kInsideX, linkX + s_half - kInsideX);
            goalY = Math.Clamp(midY + goalY, linkY - s_below + kInsideY, linkY + kAbove - kInsideY);
            (goalX, goalY) = Inside(goalX, goalY);
            if (IsBetween(fromX, fromY, goalX, goalY))
            {
                var (endX, endY) = Corner(fromX, fromY, goalX, goalY, linkX, linkY);
                float on = Math.Max(0, 1 - Length(endX - fromX, endY - fromY) / kRounds);
                (goalX, goalY) = (endX + (goalX - endX) * on, endY + (goalY - endY) * on);
            }

            float edge = Math.Min(s_half - Math.Abs(fromX - linkX), Math.Min(kAbove - (fromY - linkY), s_below + (fromY - linkY)));
            float hurry = 1 + 2 * Smooth(kHurry, kNearest, edge), stiff = kStiff * hurry;
            float moreX = stiff * stiff * (goalX - fromX) - 2 * stiff * s_speedX, moreY = stiff * stiff * (goalY - fromY) - 2 * stiff * s_speedY;
            float much = Length(moreX, moreY) / (kSpeedUp * hurry), less = 1 / MathF.Sqrt(1 + much * much);
            (s_speedX, s_speedY) = (s_speedX + moreX * less, s_speedY + moreY * less);
            float speed = Length(s_speedX, s_speedY), most = kFastest * hurry;
            if (speed > most)
                (s_speedX, s_speedY) = (s_speedX * most / speed, s_speedY * most / speed);

            // Never past a border, never without Link.
            float toX = fromX + s_speedX, toY = fromY + s_speedY;
            var (nextX, nextY) = Inside(Math.Clamp(toX, linkX - s_half + kNearest, linkX + s_half - kNearest),
                Math.Clamp(toY, linkY - s_below + kNearest, linkY + kAbove - kNearest));
            if (nextX != toX)
                s_speedX = nextX - fromX;
            if (nextY != toY)
                s_speedY = nextY - fromY;
            (s_x, s_y) = (nextX - midX, nextY - midY);
        }
    }

    // ---- Around the walls ----

    // Where the picture's middle belongs for Link's at (x, y). Beside a wall: half a picture from it. Around a wall's end: Link
    // on the wall's line is above or below the end, else beside it, and in between the picture goes over the point that is
    // both, by the angle Link sees the end at.
    private static (float X, float Y) Around(float x, float y)
    {
        const float softX = 56, softY = 40;
        const int apart = 3;   // (not on the border itself: the picture would catch on it)
        const float beside = 0.15f, both = 0.7f, past = 2.5f;
        int col = NearestX(x), row = NearestY(y);
        float dx = x - LineX(col), dy = y - LineY(row), u = Math.Abs(dx), v = Math.Abs(dy);
        bool isRight = dx >= 0, isBelow = dy >= 0;
        // The four borders that meet at the corner of four cells nearest to Link: those on his side, and the others.
        // (at the world's end the game's camera stops by itself)
        bool inX = col is > 0 and < kCells, inY = row is > 0 and < kCells;
        bool above = inX && HasWallDown(col, row - 1), below = inX && HasWallDown(col, row);
        bool before = inY && HasWallAcross(col - 1, row), after = inY && HasWallAcross(col, row);
        bool down = isBelow ? below : above, across = isRight ? after : before;
        float wide = s_half + apart, high = (isBelow ? kAbove : s_below) + apart, toU = u, toV = v;
        if (down)
            toU = Soft(u, wide, softX);
        if (across)
            toV = Soft(v, high, softY);
        if (!down && !across && (above || below || before || after))
        {
            float ratio = MathF.Log(Math.Max(v, 1) / Math.Max(u, 1));
            float over = Smooth(MathF.Log(beside), MathF.Log(both), ratio) * (1 - Smooth(wide, wide + 60, u));
            float aside = (1 - Smooth(MathF.Log(both), MathF.Log(past), ratio)) * (1 - Smooth(high, high + 100, v));
            toV = v + (Soft(v, high, softY) - v) * over;
            toU = u + (Soft(u, wide, softX) - u) * aside;
        }
        return (toU == u ? x : LineX(col) + (isRight ? toU : -toU), toV == v ? y : LineY(row) + (isBelow ? toV : -toV));
    }

    // The lines the walls are on: the cells' borders, but for those around the pyramid's sky with Link there.
    private static float LineX(int col) => !s_isOnPyramid ? col * kCell : col switch { kLeftLine => kPyramidLeft, kRightLine => kPyramidRight, _ => col * kCell };

    private static float LineY(int row) => s_isOnPyramid && row == kSkyLine ? kSkyEnd : row * kCell;

    // The line nearest to a place, for the walls on it. (The sky's are nearer to each other than a picture is wide or high:
    // theirs come first as far as they matter.)
    private static int NearestX(float x)
    {
        const int far = 268;
        return !s_isOnPyramid ? (int)MathF.Round(x / kCell) : x < kPyramidLeft + far ? Math.Min(kLeftLine, (int)MathF.Round(x / kCell))
            : x > kPyramidRight - far ? Math.Max(kRightLine, (int)MathF.Round(x / kCell)) : (kLeftLine + kRightLine) / 2;
    }

    private static int NearestY(float y)
    {
        const int near = 8;
        int row = (int)MathF.Round(y / kCell);
        return s_isOnPyramid && row == kSkyLine - 1 && y > kSkyEnd - near ? kSkyLine : row;
    }

    // Never under least, and eased into it.
    private static float Soft(float at, float least, float ease) =>
        at >= least + ease ? at : at <= least - ease ? least : least + (at - least + ease) * (at - least + ease) / (4 * ease);

    private static float Smooth(float from, float to, float at)
    {
        float t = Math.Clamp((at - from) / (to - from), 0, 1);
        return t * t * (3 - 2 * t);
    }

    private static float Length(float x, float y) => MathF.Sqrt(x * x + y * y);

    // How deep a wall goes into the picture with its middle at (x, y); 0: none does.
    private static float Depth(float x, float y)
    {
        const float near = 0.01f;
        int col = NearestX(x), row = NearestY(y);
        float dx = x - LineX(col), dy = y - LineY(row), sideways = s_half - Math.Abs(dx), deep = 0;
        if (sideways > near && dy < kAbove - near && HasWallDown(col, row - 1))
            deep = Math.Max(deep, Math.Min(sideways, kAbove - dy));
        if (sideways > near && dy > near - s_below && HasWallDown(col, row))
            deep = Math.Max(deep, Math.Min(sideways, s_below + dy));
        float upDown = dy > 0 ? kAbove - dy : s_below + dy;
        if (upDown > near && dx < s_half - near && HasWallAcross(col - 1, row))
            deep = Math.Max(deep, Math.Min(s_half - dx, upDown));
        if (upDown > near && dx > near - s_half && HasWallAcross(col, row))
            deep = Math.Max(deep, Math.Min(s_half + dx, upDown));
        return deep;
    }

    // The nearest place no wall goes through. Deep in one, after a jump, it is left as it is: the spring brings it out.
    private static (float X, float Y) Inside(float x, float y)
    {
        float deep = Depth(x, y);
        if (deep is 0 or > 2 * kJump)
            return (x, y);
        float cornerX = LineX(NearestX(x)), cornerY = LineY(NearestY(y)), best = float.MaxValue;
        (float, float) found = (x, y);
        for (int i = 0; i < 9; i++)
        {
            float atX = (i % 3) switch { 0 => x, 1 => cornerX - s_half, _ => cornerX + s_half };
            float atY = (i / 3) switch { 0 => y, 1 => cornerY - s_below, _ => cornerY + kAbove };
            float far = Length(atX - x, atY - y);
            if (far < best && Depth(atX, atY) == 0)
                (best, found) = (far, (atX, atY));
        }
        return found;
    }

    // A wall in the way of the picture going straight from one place to the other.
    private static bool IsBetween(float x, float y, float toX, float toY)
    {
        if (Depth(x, y) > 1)
            return false;
        int steps = (int)(Math.Max(Math.Abs(toX - x), Math.Abs(toY - y)) / 6) + 1;
        for (int i = 1; i <= steps; i++)
            if (Depth(x + (toX - x) * i / steps, y + (toY - y) * i / steps) > 1)
                return true;
        return false;
    }

    // The way there around the wall's end near Link: the place diagonally beside it.
    private static (float X, float Y) Corner(float x, float y, float toX, float toY, float linkX, float linkY)
    {
        const int apart = 2;
        float cornerX = LineX(NearestX(linkX)), cornerY = LineY(NearestY(linkY)), best = float.MaxValue;
        (float, float) found = (toX, toY);
        for (int i = 0; i < 4; i++)
        {
            float atX = cornerX + ((i & 1) == 0 ? -1 : 1) * (s_half + apart), atY = cornerY + (i < 2 ? -s_below - apart : kAbove + apart);
            if (Depth(atX, atY) > 0 || IsBetween(x, y, atX, atY))
                continue;
            float far = Length(atX - x, atY - y) + Length(toX - atX, toY - atY) + (IsBetween(atX, atY, toX, toY) ? 1000 : 0);
            if (far < best)
                (best, found) = (far, (atX, atY));
        }
        return found;
    }

    // The border down from a corner of four cells, and the one to the right of it: a wall, the world's end, or one the game
    // cannot show both sides of (OpenWorld.LooksAlike).
    private static bool HasWallDown(int col, int row) =>
        col is <= 0 or >= kCells ? IsEnd(row) : (uint)row < kCells && (s_east[row * kCells + col - 1] || IsUnlike(row * kCells + col - 1, row * kCells + col));

    private static bool HasWallAcross(int col, int row) =>
        row is <= 0 or >= kCells ? IsEnd(col) : (uint)col < kCells && (s_south[(row - 1) * kCells + col] || IsUnlike((row - 1) * kCells + col, row * kCells + col));

    private static bool IsEnd(int along) => (uint)along < kCells;

    private static bool IsUnlike(int cell, int other) =>
        !OpenWorld.LooksAlike(Overworld.GameAreaHead(cell) | s_world, Overworld.GameAreaHead(other) | s_world);

    // The picture at (x, y) is over areas the game can show with Link's.
    private static bool IsLike(int area, float x, float y)
    {
        int col = Math.Clamp((int)(x + s_half) / kCell, 0, kCells - 1), row = Math.Clamp((int)(y + kAbove) / kCell, 0, kCells - 1);
        return OpenWorld.LooksAlike(area, Overworld.GameAreaHead(row * kCells + col) | s_world);
    }

    // Link in the picture at (x, y), or not far out of it.
    private static bool HasLink(int x, int y, int width) =>
        link_x_coord >= x - kElsewhere && link_x_coord + kLinkWidth <= x + width + kElsewhere
        && link_y_coord >= y - kElsewhere && link_y_coord + kLinkHeight <= y + kAbove + s_below + kElsewhere;

    // ---- The walls ----

    // The borders the picture stays on one side of, chosen by eye: the ground at all others was made to meet (OwBorders).
    // (cell, the border: to its east or to its south)
    // Around the pyramid's sky, only with Link on the pyramid: from anywhere else the river shows there (OwBorders.ShowFromOutside).
    // Left and right they are not on the border but at the pyramid's foot, as its river would end at the sky, and they reach
    // down as far as the sky.
    private const int kPyramidLeft = 1616, kPyramidRight = 2464, kSkyEnd = 1696;
    private const int kLeftLine = 3, kRightLine = 5, kSkyLine = 4;
    private static readonly (int Cell, bool IsEast)[] s_pyramidWalls = { (0x13, false), (0x14, false), (0x1a, true), (0x1c, true) };

    // North of the castle, only from its own side: from north of the moat its back does not show (OwBorders.Picture).
    private static readonly (int Cell, bool IsEast)[] s_castleWalls = { (0x13, false), (0x14, false) };

    private static void FindWalls(int world, bool isOnPyramid, bool isAtCastle)
    {
        (s_world, s_isOnPyramid, s_isAtCastle) = (world, isOnPyramid, isAtCastle);
        Array.Clear(s_east);
        Array.Clear(s_south);
        if (ParallelWorlds.On)
            Add(PwBorders.Walls(world));
        if (OwLayout.IsOtherMap)
            return;   // (another world than the game's: nothing is known of its borders)
        if (isOnPyramid)
            Add(s_pyramidWalls);
        if (isAtCastle)
            Add(s_castleWalls);

        static void Add((int Cell, bool IsEast)[] walls)
        {
            foreach (var (cell, isEast) in walls)
                (isEast ? s_east : s_south)[cell] = true;
        }
    }

    private static void Move(int dx, int dy)
    {
        BG2HOFS_copy2 = (ushort)(BG2HOFS_copy2 + dx);
        BG1HOFS_copy2 = (ushort)(BG1HOFS_copy2 + dx);
        BG2VOFS_copy2 = (ushort)(BG2VOFS_copy2 + dy);
        BG1VOFS_copy2 = (ushort)(BG1VOFS_copy2 + dy);
        camera_x_coord_scroll_low = (ushort)(camera_x_coord_scroll_low + dx);
        camera_x_coord_scroll_hi = (ushort)(camera_x_coord_scroll_hi + dx);
        camera_y_coord_scroll_low = (ushort)(camera_y_coord_scroll_low + dy);
        camera_y_coord_scroll_hi = (ushort)(camera_y_coord_scroll_hi + dy);
    }

    private static int U16(int at) => BitConverter.ToUInt16(g_ram, at);

    private static void SetU16(int at, int value)
    {
        g_ram[at] = (byte)value;
        g_ram[at + 1] = (byte)(value >> 8);
    }
}
