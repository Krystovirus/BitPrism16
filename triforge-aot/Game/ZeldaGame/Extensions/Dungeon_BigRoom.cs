using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

public static partial class Dungeon
{
    /// <summary>
    /// Port: the shutters of the current room (a part of a mod's big room: <see cref="DungBigRoom"/>) go up or down: with
    /// <paramref name="shown"/> as the game moves them, else all at once with no sound.
    /// </summary>
    internal static void BigRoom_MoveShutters(bool down, bool shown)
    {
        if (dung_flag_trapdoors_down != 0 == down && shown)
            return;
        dung_flag_trapdoors_down = (ushort)(down ? 1 : 0);
        if (shown)
        {
            dung_cur_door_pos = 0;
            door_animation_step_indicator = 0;
            sound_effect_2 = 0x1b;
            submodule_index = 5;
            return;
        }
        door_open_closed_counter = (byte)(down ? 0 : 4);
        int doors = RoomStore.AllDoors(dungeon_room_index) ? System.Math.Max(16, DoorSlots.NextTwin) : 16;
        for (int k = 0; k < doors; k++)
        {
            if ((Get_door_type_and_slot(k) & 0xfe) is not (kDoorType_Shutter or kDoorType_ShuttersTwoWay) || DoorInclOpen(DoorBit(k, k)) != down)
                continue;
            if (down)
                ClearDoorIncl(DoorBit(k, k));
            else
                SetDoorIncl(DoorBit(k, k));
            DrawShutterDoorSteps(k);
            Dungeon_LoadToggleDoorAttr_OtherEntry(k);
        }
    }

    /// <summary>
    /// Port: the lock of door <paramref name="door"/> of the current room opens, no key taken: with <paramref name="shown"/> as
    /// when Link opens it, else at once with no sound. It stays open in the game file. Nothing on a door that has no lock now.
    /// </summary>
    internal static void BigRoom_OpenLock(int door, bool shown)
    {
        for (int at = 0; at < 0x2000; at++)
        {
            byte attr = Get_dung_bg2_attr_table(at);
            if (attr < 0xf0 || DoorSlotAt(at, attr) != door)
                continue;
            if (shown)
            {
                door_animation_step_indicator = 0;
                dung_cur_door_pos = (ushort)at;
                submodule_index = 4;
                sound_effect_2 = 20;
                return;
            }
            SetDoorIncl(DoorBit(door, door & 7));
            SetDoorOpened(DoorBit(door, door & 7));
            door_open_closed_counter = 4;
            DrawDoorOpening_Step1(door, 0);
            Dungeon_LoadToggleDoorAttr_OtherEntry(door);
            if ((byte)Get_door_type_and_slot(door) is >= kDoorType_StairMaskLocked0 and <= kDoorType_StairMaskLocked3)
                DrawCompletelyOpenDoor();
            DungBigRoom.LockOpened(door);   // its other face, past the seam
            Dung_SaveDataForCurrentRoom();
            return;
        }
    }
}
