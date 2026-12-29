using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>
/// A sprite drawn at another size by a mod (in thousandths: 2000 twice as big): its body for touching grows or shrinks
/// with it around its feet (the bottom middle of its 16 x 16 place), as its picture does. Never used without mods.
/// </summary>
public static class ExtSpriteSize
{
    // the box's sides stay under 128 pixels: the overlap test (CheckIfHitBoxesOverlap) adds two sizes in a byte
    private const int kMaxSide = 127;

    /// <summary>Sprite_SetupHitBox's box of sprite k (its place on the world, its size) scaled around its feet.</summary>
    public static void ScaleHitBox(int k, ref Sprite.SpriteHitBox hb, int scale)
    {
        if (hb.r10_spr_xhi == 0x80)
            return;   // no box (below the ground)
        int x = hb.r4_spr_xlo | hb.r10_spr_xhi << 8, y = hb.r5_spr_ylo | hb.r11_spr_yhi << 8;
        int footX = Sprite.Sprite_GetX(k) + 8, footY = Sprite.Sprite_GetY(k) + 16 - sprite_z[k];
        int w = System.Math.Clamp(hb.r6_spr_xsize * scale / 1000, 1, kMaxSide);
        int h = System.Math.Clamp(hb.r7_spr_ysize * scale / 1000, 1, kMaxSide);
        x = footX + (short)(x - footX) * scale / 1000;   // (short: the box may lie over the edge of the 16 bits its place has)
        y = footY + (short)(y - footY) * scale / 1000;
        hb.r4_spr_xlo = (byte)x;
        hb.r10_spr_xhi = (byte)(x >> 8);
        hb.r5_spr_ylo = (byte)y;
        hb.r11_spr_yhi = (byte)(y >> 8);
        hb.r6_spr_xsize = (byte)w;
        hb.r7_spr_ysize = (byte)h;
    }

    /// <summary>
    /// Sprite k's body as a mod says it (from its place, raised by its height): as it is for the overlap test, and in the game's bytes,
    /// 127 pixels a side at most around the same middle, for what reads them.
    /// </summary>
    public static void OwnHitBox(int k, ref Sprite.SpriteHitBox hb, Sprite.SpriteHitBox.Own body)
    {
        if (hb.r10_spr_xhi == 0x80)
            return;
        var own = new Sprite.SpriteHitBox.Own(Sprite.Sprite_GetX(k) + body.X, Sprite.Sprite_GetY(k) - sprite_z[k] + body.Y, body.Width, body.Height);
        hb.own = own;
        int w = System.Math.Min(own.Width, kMaxSide), h = System.Math.Min(own.Height, kMaxSide);
        int x = own.X + (own.Width - w) / 2, y = own.Y + (own.Height - h) / 2;
        (hb.r4_spr_xlo, hb.r10_spr_xhi, hb.r6_spr_xsize) = ((byte)x, (byte)(x >> 8), (byte)w);
        (hb.r5_spr_ylo, hb.r11_spr_yhi, hb.r7_spr_ysize) = ((byte)y, (byte)(y >> 8), (byte)h);
    }

    /// <summary>CheckIfHitBoxesOverlap with a mod's body.</summary>
    public static bool Overlaps(in Sprite.SpriteHitBox hb)
    {
        if (hb.r9_yhi == 0x80)
            return false;   // (Link cannot be touched)
        var own = hb.own.Value;
        int x = hb.r0_xlo | hb.r8_xhi << 8, y = hb.r1_ylo | hb.r9_yhi << 8;
        return x < own.X + own.Width && own.X < x + hb.r2 && y < own.Y + own.Height && own.Y < y + hb.r3;
    }

    /// <summary>Sprite_SetupHitBox00's touch of Link (a 23 x 24 box by the sprite) for sprite k at its size.</summary>
    public static bool TouchesLink(int k, int scale)
    {
        int dx = SpriteAim.LinkX - cur_sprite_x, dy = SpriteAim.LinkY - cur_sprite_y + sprite_z[k];
        // the game's box: dx in [-11, 12), dy in [-16, 8) from the sprite's place to Link's; scaled around the point
        // where both stand on the same spot (their feet together)
        int left = -11 * scale / 1000, right = 12 * scale / 1000;
        int top = -16 * scale / 1000, bottom = 8 * scale / 1000;
        return dx >= left && dx < right && dy >= top && dy < bottom;
    }
}
