using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

public static partial class Sprite
{
    /// <summary>
    /// One of the game's bosses, or a part of one, ended by a mod: as by Link's last blow (its explosions, the other parts still
    /// up, its heart container, its room marked by it), where the other sprites just vanish in a puff. False for those.
    /// </summary>
    public static bool Sprite_EndBoss(int k)
    {
        byte type = sprite_type[k];
        if ((kSpriteInit_Flags[type] & 2) == 0 || type == 0x52)   // (King Zora: the flag of its cry only)
            return false;
        if (sprite_state[k] < 9 || Ends(k, type))
            return true;
        DungBigRoom.Wake(k);
        tmp_counter = sprite_state[k];
        sprite_health[k] = 0;
        sprite_give_damage[k] = 0;
        Sprite_OutOfHealth(k);
        return true;
    }

    // it is ending already (its own end runs with the state of a live one)
    private static bool Ends(int k, byte type) => type switch
    {
        0x09 => sprite_ai_state[k] == 3,
        0xcb or 0xcc or 0xcd => (sprite_ai_state[k] & 0x80) != 0,
        0x7a => sprite_ai_state[k] == (is_in_dark_world == 0 ? 10 : 8),
        _ => false,
    };
}
