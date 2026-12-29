using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port (mods): an enemy may be after somebody else than Link, a companion of his. The game's enemies only know Link, by his place in
/// memory: while such an enemy has its turn, that is the other's. What is about Link's own body (his hit boxes, his sword, a blow
/// against him) goes by <see cref="LinkX"/> and <see cref="LinkY"/>, always his real place.
/// </summary>
public static class SpriteAim
{
    private static bool s_on;
    private static ushort s_x, s_y, s_otherX, s_otherY;

    /// <summary>The sprite that has its turn is after somebody else.</summary>
    public static bool IsAway => s_on;
    /// <summary>Where Link really is.</summary>
    public static ushort LinkX => s_on ? s_x : link_x_coord;
    /// <inheritdoc cref="LinkX"/>
    public static ushort LinkY => s_on ? s_y : link_y_coord;

    internal static void Begin(int k)
    {
        if (s_on || sprite_state[k] != 9 || GameHost.Enemies.AimOf(k) is not { } at)
            return;
        (s_x, s_y, s_otherX, s_otherY, s_on) = (link_x_coord, link_y_coord, (ushort)at.X, (ushort)at.Y, true);
        (link_x_coord, link_y_coord) = (s_otherX, s_otherY);
    }

    internal static void End()
    {
        if (!s_on)
            return;
        s_on = false;
        // (a sprite that puts Link somewhere, one that holds him: that stays)
        if (link_x_coord == s_otherX) link_x_coord = s_x;
        if (link_y_coord == s_otherY) link_y_coord = s_y;
    }
}
