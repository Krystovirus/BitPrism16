using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

public static partial class Dungeon
{
    /// <summary>A tag no room of the game has: its chests stay hidden until <see cref="ShowHiddenChests"/>. It does nothing by itself.</summary>
    internal const byte kTagHidesChests = 0x40;

    private static void RoomTag_HiddenByMod(int k) { }

    /// <summary>The chests a mod kept hidden appear, as those of the game's tags do. False: none were.</summary>
    public static bool ShowHiddenChests()
    {
        for (int k = 0; k < 2; k++)
            if (Get_dung_hdr_tag(k) == kTagHidesChests)
            {
                if (dung_num_chests_x2 != 0)
                    RoomTag_OperateChestReveal(k);
                else
                    Set_dung_hdr_tag(k, 0);
                return true;
            }
        return false;
    }

    /// <summary>
    /// The 2 x 2 tiles of the floor at a place of the world fall away, as a crumbling floor's do. Gives what was there, its tiles and their
    /// behaviors, for <see cref="MendFloor"/>; null: nothing can fall now (no garnish is free).
    /// </summary>
    public static ushort[] DropFloor(int x, int y)
    {
        int j = Sprite.GarnishAlloc();
        if (j < 0)
            return null;
        int pos = (y & 0x1f8) << 3 | (x & 0x1f8) >> 3;
        var was = new ushort[8];
        for (int n = 0; n < 4; n++)
        {
            int at = pos + (n >> 1) + (n & 1) * 64;
            (was[n], was[n + 4]) = (Get_dung_bg2(at), Get_dung_bg2_attr_table(at));
        }
        garnish_type[j] = 3;
        (garnish_x_lo[j], garnish_x_hi[j]) = ((byte)x, (byte)(x >> 8));
        (garnish_y_lo[j], garnish_y_hi[j]) = ((byte)(y + 16), (byte)(y + 16 >> 8));
        garnish_countdown[j] = 31;
        garnish_active = 31;
        sound_effect_1 = (byte)(Misc.CalculateSfxPan_Arbitrary((byte)x) | 0x1f);
        return was;
    }

    /// <summary>The floor <see cref="DropFloor"/> took is there again.</summary>
    public static void MendFloor(int x, int y, ushort[] was)
    {
        int pos = (y & 0x1f8) << 3 | (x & 0x1f8) >> 3, off = vram_upload_offset >> 1;
        for (int n = 0; n < 4; n++)
        {
            int at = pos + (n >> 1) + (n & 1) * 64;
            Set_dung_bg2(at, was[n]);
            Set_dung_bg2_attr_table(at, (byte)was[n + 4]);
            Set_vram_upload_data(off + n * 3, Dungeon_MapVramAddr((ushort)at));
            Set_vram_upload_data(off + n * 3 + 1, 0x100);
            Set_vram_upload_data(off + n * 3 + 2, was[n]);
        }
        Set_vram_upload_data(off + 12, 0xffff);
        vram_upload_offset += 24;
        nmi_load_bg_from_vram = 1;
    }

    /// <summary>The room has doors that shut and open by themselves.</summary>
    public static bool HasShutters()
    {
        for (int i = 0; i < 64; i++)
            if ((Get_door_type_and_slot(i) & 0xfe) is kDoorType_ShuttersTwoWay or kDoorType_Shutter or kDoorType_ShutterTrapUR or kDoorType_ShutterTrapDL)
                return true;
        return false;
    }

    /// <summary>Torch <paramref name="torch"/> of the room goes out.</summary>
    public static void PutOutTorch(int torch)
    {
        byte_7E0333 = (byte)(0xc0 + (torch & 15));
        ObjectSlots.AimAtTorch(torch);
        Dungeon_ExtinguishTorch();
    }
}
