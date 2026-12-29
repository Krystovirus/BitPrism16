using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>Port (modding): which sprite made each one that another put there (an Octorok's rock, a soldier's arrow), told as it is made.</summary>
public static class SpriteMakers
{
    private const int kNone = -1;

    // By slot: the maker's slot, its type then, and the type of what it made (another sprite in the slot since was not made by it).
    private static readonly int[] s_slot = new int[ExtSpriteSlots.First + ExtSpriteSlots.Most], s_type = new int[s_slot.Length], s_made = new int[s_slot.Length];
    // Put there by hand and not set up yet (state 8): its maker is told before the game's set-up of it, which would forget it.
    private static readonly bool[] s_waits = new bool[s_slot.Length];

    /// <summary>A trap of the room runs (an overlord: Stalfos that drop, Wizzrobes that appear...): the numbers it gives are its own, not a sprite's.</summary>
    public static bool ByTrap { get; set; }

    /// <summary>Sprite <paramref name="k"/> has just made <paramref name="made"/> (a trap: no sprite did).</summary>
    public static void Set(int made, int k)
    {
        if (ByTrap)
            Forget(made);
        else
            (s_slot[made], s_type[made], s_made[made], s_waits[made]) = (k + 1, sprite_type[k], sprite_type[made], sprite_state[made] == 8);
    }

    /// <summary>The slot that made sprite k; -1: no other sprite did.</summary>
    public static int SlotOf(int k) => s_slot[k] != 0 && s_made[k] == sprite_type[k] && sprite_state[k] != 0 ? s_slot[k] - 1 : kNone;

    /// <summary>The type its maker had, -1 with none.</summary>
    public static int TypeOf(int k) => SlotOf(k) == kNone ? kNone : s_type[k];

    /// <summary><see cref="SlotOf"/> and <see cref="TypeOf"/> of one that is just gone too (a shot as it hits).</summary>
    public static int LastSlotOf(int k) => s_slot[k] != 0 && s_made[k] == sprite_type[k] ? s_slot[k] - 1 : kNone;
    public static int LastTypeOf(int k) => LastSlotOf(k) == kNone ? kNone : s_type[k];

    /// <summary>What sprite k is was made by none (the game put it there).</summary>
    public static void Forget(int k) => (s_slot[k], s_waits[k]) = (0, false);

    /// <summary>The game sets sprite k up: made by none, but for one whose maker was told before.</summary>
    public static void Starts(int k)
    {
        if (!s_waits[k] || s_made[k] != sprite_type[k])
            Forget(k);
        s_waits[k] = false;
    }

    /// <summary>Sprite k was shot, thrown or dropped by another: some shots are of the type that shoots them (a Stalfos's bone, a Wizzrobe's beam).</summary>
    public static bool IsShot(int k) => sprite_type[k] is 0x0c or 0x1b or 0x50 or 0x61 or 0x70 or 0x7b or 0x87 or 0x89 or 0xa4 or 0xbf or 0xd1
        || SlotOf(k) != kNone && sprite_type[k] is (0x4a or 0x55 or 0x9b or 0xa5 or 0xa7 or 0xa8 or 0xa9);
}
