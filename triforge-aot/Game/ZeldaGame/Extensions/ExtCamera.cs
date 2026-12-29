using System;
using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port (modding): the camera led by a mod (cutscenes). The game's camera follows Link: each frame
/// Overworld_OperateCameraScroll / Dungeon_HandleCamera scroll the view when his position, moved by his velocity, is
/// past the scroll thresholds (outdoors that also streams the map's tiles in). While <see cref="Active"/>, those two
/// run on a point of their own instead of Link: it starts where Link is and moves toward the target a few pixels a
/// frame, so the view travels with the game's own scrolling, bounds and tile streaming; Link's own values are put
/// back right after. Inactive without mods: the original game is untouched.
/// </summary>
public static class ExtCamera
{
    public static bool Active;
    /// <summary>The point the camera follows now, and where it goes (Link's coordinates: top left of his body).</summary>
    public static int X, Y, TargetX, TargetY;
    /// <summary>Pixels a frame.</summary>
    public static int Speed = 2;
    /// <summary>Going back to Link: the game's camera again once the point is on him.</summary>
    public static bool Returning;
    private static bool s_running;

    /// <summary>
    /// A mod's own way of following Link (Game.Camera.FollowWith), asked each time the game's camera runs: the point to look at (as
    /// his body's middle would be), or null for Link himself. Not while the camera is led (<see cref="Active"/>).
    /// </summary>
    public static Func<(int X, int Y)?> Rule;
    /// <summary>How far from Link that has the camera now; how many pixels a frame that may change by.</summary>
    public static int OffX, OffY, RuleSpeed = 4;

    /// <summary>The camera does not simply follow Link.</summary>
    public static bool Leads => Active || Rule != null || OffX != 0 || OffY != 0;

    // He stays well inside the game's picture, whatever the mod asks.
    private const int kFarX = 104, kFarY = 80;

    /// <summary>The camera goes this way (Game.Camera.Play), rather than straight to a target; the parts of a pixel past X and Y.</summary>
    public static CameraPath Path;
    public static double PartX, PartY;

    /// <summary>Leads the camera along points, from where it is.</summary>
    public static void Follow(ReadOnlySpan<CameraPath.Point> points)
    {
        Start();
        Path = new CameraPath(X, Y, ExtZoom.Zoom, points);
    }

    /// <summary>Starts leading the camera from where Link is.</summary>
    public static void Start()
    {
        Path = null;
        PartX = PartY = 0;
        if (!Active)
        {
            X = link_x_coord + OffX;   // (from where the mod's own way of following him has it)
            Y = link_y_coord + OffY;
            OffX = OffY = 0;
        }
        Active = true;
        Returning = false;
    }

    /// <summary>Link is out of the view the camera shows (not drawn: his sprites' 8-bit OAM y would wrap onto it).</summary>
    public static bool LinkOffView
    {
        get
        {
            int x = link_x_coord - BG2HOFS_copy2, y = link_y_coord - BG2VOFS_copy2;
            if (ZeldaRtl.Env.ppu is { ReachesFar: true })   // (drawn wherever a larger picture shows him: FarObjects)
            {
                ViewReach.Refresh();
                return x < -32 - ViewReach.Left || x > 256 + ViewReach.Right || y < -40 - ViewReach.Top || y > 232 + ViewReach.Bottom;
            }
            return x < -32 - Snes.Ppu.kPpuExtraLeftRight || x > 256 + Snes.Ppu.kPpuExtraLeftRight || y < -20 || y > 232;   // (his body is 24 high)
        }
    }

    /// <summary>The point is at its target (or back on Link).</summary>
    public static bool Arrived => !Active || Path == null && X == TargetX && Y == TargetY;

    /// <summary>
    /// Called at the top of the game's camera functions: true when it ran <paramref name="cameraFunction"/> on the
    /// camera's point (the caller returns), false to run the game's own way. In rooms the camera's bounds are the
    /// room part (quadrant) the point is in, as the game's are the one Link is in (its pages of 256 pixels).
    /// </summary>
    public static bool Run(Action cameraFunction, bool room = false)
    {
        if (s_running || !Leads)
            return false;
        if (!Active)
            return RunRule(cameraFunction, room);
        if (Returning)
        {
            TargetX = link_x_coord;
            TargetY = link_y_coord;
        }
        int dx = Math.Clamp(TargetX - X, -Speed, Speed), dy = Math.Clamp(TargetY - Y, -Speed, Speed);
        bool over = false;
        if (Path is { } path)
        {
            var (x, y, zoom) = path.Next(link_x_coord, link_y_coord);
            int wholeX = (int)Math.Floor(x), wholeY = (int)Math.Floor(y);
            // (the velocity the game scrolls by has a byte)
            (dx, dy) = (Math.Clamp(wholeX - X, -120, 120), Math.Clamp(wholeY - Y, -120, 120));
            (PartX, PartY) = (x - wholeX, y - wholeY);
            if (path.HasZoom)
                ExtZoom.Put(zoom);
            if (path.Ended)
            {
                (TargetX, TargetY, Path, over) = (wholeX, wholeY, null, path.EndsOnLink);
                PartX = PartY = 0;
            }
        }
        X += dx;
        Y += dy;
        ushort lx = link_x_coord, ly = link_y_coord;
        byte vx = link_x_vel, vy = link_y_vel;
        link_x_coord = (ushort)X;
        link_y_coord = (ushort)Y;
        link_x_vel = (byte)dx;
        link_y_vel = (byte)dy;
        RoomBounds bx = room_bounds_x, by = room_bounds_y;
        if (room)
        {
            int px = (X >> 8) - (lx >> 8), py = (Y >> 8) - (ly >> 8);
            room_bounds_x = new RoomBounds { a0 = (ushort)(bx.a0 + px * 0x100), b0 = bx.b0, a1 = (ushort)(bx.a1 + px * 0x100), b1 = bx.b1 };
            room_bounds_y = new RoomBounds { a0 = (ushort)(by.a0 + py * 0x100), b0 = by.b0, a1 = (ushort)(by.a1 + py * 0x100), b1 = by.b1 };
        }
        s_running = true;
        try { cameraFunction(); }
        finally
        {
            s_running = false;
            if (room)
            {
                room_bounds_x = bx;
                room_bounds_y = by;
            }
            link_x_coord = lx;
            link_y_coord = ly;
            link_x_vel = vx;
            link_y_vel = vy;
        }
        if (over || Returning && X == link_x_coord && Y == link_y_coord)
            Active = Returning = false;
        return true;
    }

    private static bool RunRule(Action cameraFunction, bool room)
    {
        int x = 0, y = 0, wasX = OffX, wasY = OffY;
        if (Rule?.Invoke() is { } at)
        {
            x = Math.Clamp(at.X - 8 - link_x_coord, -kFarX, kFarX);
            y = Math.Clamp(at.Y - 12 - link_y_coord, -kFarY, kFarY);
        }
        OffX += Math.Clamp(x - OffX, -RuleSpeed, RuleSpeed);
        OffY += Math.Clamp(y - OffY, -RuleSpeed, RuleSpeed);
        // The next area or room scrolls in from where the view is, which the game has at the edge Link leaves by: the closer he is to
        // an edge, the less the camera may look away from it.
        int left, right, top, bottom;
        if (room)
        {
            int qx = quadrant_fullsize_x >> 1, qy = quadrant_fullsize_y >> 1;
            (left, right, top, bottom) = (room_bounds_x[qx], room_bounds_x[qx + 2] + 256, room_bounds_y[qy], room_bounds_y[qy + 2] + 224);
        }
        else
            (left, right, top, bottom) = (ow_scroll_vars0.xstart, ow_scroll_vars0.xend + 256, ow_scroll_vars0.ystart, ow_scroll_vars0.yend + 224);
        OffX = Math.Clamp(OffX, -Away(right - link_x_coord - 16), Away(link_x_coord - left));
        OffY = Math.Clamp(OffY, -Away(bottom - link_y_coord - 24), Away(link_y_coord - top));

        ushort lx = link_x_coord, ly = link_y_coord;
        byte vx = link_x_vel, vy = link_y_vel;
        link_x_coord = (ushort)(lx + OffX);
        link_y_coord = (ushort)(ly + OffY);
        // The game scrolls by as much as he moved: here by as much as the point did.
        link_x_vel = (byte)Math.Clamp((sbyte)vx + OffX - wasX, -120, 120);
        link_y_vel = (byte)Math.Clamp((sbyte)vy + OffY - wasY, -120, 120);
        s_running = true;
        try { cameraFunction(); }
        finally
        {
            s_running = false;
            (link_x_coord, link_y_coord, link_x_vel, link_y_vel) = (lx, ly, vx, vy);
        }
        return true;

        static int Away(int fromEdge) => Math.Max(0, (fromEdge - 32) * 2);
    }

    /// <summary>
    /// A state put back, whose view a mod had led away from Link: the game's camera only follows his steps, from wherever it is, so the
    /// view goes back to him first. (In play he is always on the console's screen: nothing is done then.)
    /// </summary>
    public static void BackToLinkOffScreen()
    {
        if (Active || submodule_index != 0 || main_module_index is not (7 or 9 or 0x0b))
            return;
        int x = link_x_coord - BG2HOFS_copy2, y = link_y_coord - BG2VOFS_copy2;
        if (x is >= -16 and <= 256 && y is >= -24 and <= 224)
            return;
        Start();
        (X, Y) = (BG2HOFS_copy2 + 120, BG2VOFS_copy2 + 100);
        Speed = 16;
        Returning = true;
    }

    /// <summary>The camera on Link again at once, a mod's own way of following him kept.</summary>
    public static void Stop()
    {
        Active = Returning = false;
        Path = null;
        PartX = PartY = OffX = OffY = 0;
    }
}
