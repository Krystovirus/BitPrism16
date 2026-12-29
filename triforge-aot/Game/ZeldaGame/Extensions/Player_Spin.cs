using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

public static partial class Player
{
    // Port: Link walked on as he spun (a mod's) and does something else now: the spin's own is put away, as when he is struck in it (LinkState_SpinAttack).
    private static void SpinWalkedOff()
    {
        for (int i = 4; i >= 0; i--)
            if (ancilla_type[i] is 0x2a or 0x2b)
                ancilla_type[i] = 0;
        link_cant_change_direction &= unchecked((byte)~1);
        link_delay_timer_spin_attack = 0;
        button_b_frames = 0;
        button_mask_b_y = 0;
        bitfield_for_a_button = 0;
        state_for_spin_attack = 0;
        step_counter_for_spin_attack = 0;
        fallhole_var1 = 0;
        HandleIndoorCameraAndDoors();
    }
}
