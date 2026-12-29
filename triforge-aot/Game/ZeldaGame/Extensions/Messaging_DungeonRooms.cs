using System;
using Triforge.Snes;
using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>Port: the rooms of the game's dungeons as their map (X) lays them out, for a map drawn elsewhere. Reads only.</summary>
public static partial class Messaging
{
    /// <summary>No room at that place of a floor.</summary>
    internal const int NoRoom = 0xf;

    /// <summary>Link is in a dungeon of the game that has a map.</summary>
    internal static bool InMappedDungeon => DungeonsHaveMaps && player_is_indoors != 0 && cur_palace_index_x2 >> 1 < kDungMap_Tab5.Length;

    /// <summary>The game's dungeons have a map. Parallel Worlds' have none (02:8908): its data still holds the USA's, of other rooms.</summary>
    internal static bool DungeonsHaveMaps => !ParallelWorlds.On;

    private static int DungeonHere => cur_palace_index_x2 >> 1;

    /// <summary>The floors of the dungeon Link is in, or of dungeon <paramref name="dung"/> (0-13), from the lowest (-1: the first basement)
    /// to the highest (0: the ground floor).</summary>
    internal static (int Low, int High) DungeonFloors() => DungeonFloors(DungeonHere);
    internal static (int Low, int High) DungeonFloors(int dung)
    {
        int t = kDungMap_Tab5[dung];
        return (-(t & 0xf), (t >> 4 & 0xf) - 1);
    }

    /// <summary>The 25 rooms of a floor, five a row (<see cref="NoRoom"/>: none there).</summary>
    internal static int[] DungeonFloorRooms(int floor) => DungeonFloorRooms(DungeonHere, floor);
    internal static int[] DungeonFloorRooms(int dung, int floor)
    {
        var rooms = new int[25];
        Array.Fill(rooms, NoRoom);
        var layout = Assets.kDungMap_FloorLayout(dung);
        int from = (floor - DungeonFloors(dung).Low) * 25;
        if (layout.ptr != null && from >= 0 && from + 25 <= layout.size)
            for (int i = 0; i < 25; i++)
                rooms[i] = layout.ptr[layout.offset + from + i];
        return rooms;
    }

    /// <summary>A floor's side on the map, in tiles: five rooms of 2 x 2.</summary>
    internal const int FloorTiles = 10;

    private const int kBlankTile = 0xb00;

    /// <summary>
    /// A floor as the map draws it, 10 x 10 tiles (0: nothing there): each quarter of a room in its own shape once Link was in
    /// it, and with the dungeon's map all the others, dim.
    /// </summary>
    internal static ushort[] DungeonFloorTiles(int floor) => DungeonFloorTiles(DungeonHere, floor);
    internal static ushort[] DungeonFloorTiles(int dung, int floor)
    {
        var tiles = new ushort[FloorTiles * FloorTiles];
        var rooms = DungeonFloorRooms(dung, floor);
        int mask = kUpperBitmasks[dung];
        for (int i = 0; i < rooms.Length; i++)
        {
            if (rooms[i] == NoRoom)
                continue;
            int shape = DungeonRoomShape(dung, rooms[i]), seen = DungeonRoomSeen(dung, rooms[i]);
            for (int q = 0; q < 4; q++)
                if (DungeonMap_RoomQuadrant(kDungMap_Tab23[shape + q], seen, 8 >> q, mask) is var tile && tile != kBlankTile)
                    tiles[(i / 5 * 2 + q / 2) * FloorTiles + i % 5 * 2 + q % 2] = tile;
        }
        return tiles;
    }

    // A room's four tiles in kDungMap_Tab23, found as DungeonMap_DrawSingleRowOfRooms does: by how many rooms come before it.
    private static int DungeonRoomShape(int dung, int room)
    {
        MemBlk layout = Assets.kDungMap_FloorLayout(dung), shapes = Assets.kDungMap_Tiles(dung);
        int count = 0;
        for (int k = 0; layout.ptr[layout.offset + k] != room; k++)
            count += layout.ptr[layout.offset + k] != NoRoom ? 1 : 0;
        return shapes.ptr[shapes.offset + count] * 4;
    }

    /// <summary>The quarters the map draws of a room it has: 8 the top left one, 4 the top right, 2 the bottom left, 1 the bottom right.</summary>
    internal static int DungeonRoomQuarters(int dung, int room)
    {
        int shape = DungeonRoomShape(dung, room), quarters = 0;
        for (int q = 0; q < 4; q++)
            if (kDungMap_Tab23[shape + q] != kBlankTile)
                quarters |= 8 >> q;
        return quarters;
    }

    /// <summary>The quarters of a dungeon's room Link has been in, the same bits: those the game file has, and those since he came in
    /// when he is there (in a mod's copy of the room, its number's low byte the room's).</summary>
    internal static int DungeonRoomSeen(int dung, int room) =>
        (Get_save_dung_info(room) | (dung == DungeonHere && player_is_indoors != 0 && room == (RoomStore.Here & 0xff) ? dung_quadrants_visited : 0)) & 0xf;

    /// <summary>The picture of <see cref="DungeonFloorTiles"/>, 80 x 80, with the map's own graphics and colors from the game's data.</summary>
    internal static Ppu.ExtImage DungeonFloorPicture(ushort[] tiles) => DungeonFloorPicture(DungeonHere, tiles);
    internal static Ppu.ExtImage DungeonFloorPicture(int dung, ushort[] tiles) => LoadGfx.DungeonMapPicture(tiles, FloorTiles, dung);

    /// <summary>The boss's skull, and where the map puts it in his room (pixels of the 16 a room has).</summary>
    internal static (Ppu.ExtImage Picture, int X, int Y) DungeonBossMark()
    {
        int dung = DungeonHere, at = kDungMap_Tab37[dung];
        return (LoadGfx.DungeonMapSkull(dung), at >> 8 & 0xff, at & 0xff);
    }

    /// <summary>The room Link is in, as the map shows it (three rooms stand for others there).</summary>
    internal static int DungeonMapRoom() => DungeonMapRoom(RoomStore.Here) & 0xff;
    internal static int DungeonMapRoom(int room)
    {
        int at = Array.IndexOf(kDungMap_Tab21, (ushort)room);
        return at < 0 ? room : kDungMap_Tab22[at];
    }

    /// <summary>The room of a dungeon's boss, its floor, and where he is in it (pixels of the 16 a room has on the map); null: the map
    /// marks none.</summary>
    internal static (int Room, int Floor, int X, int Y)? BossOfDungeon(int dung)
    {
        int at = kDungMap_Tab37[dung];
        return kDungMap_Tab28[dung] < 0 || at < 0 ? null : (kDungMap_Tab25[dung], (sbyte)kDungMap_Tab28[dung], at >> 8 & 0xff, at & 0xff);
    }

    /// <summary>The boss's room and its floor, as the compass shows it; null: no compass, no boss there, or it is beaten.</summary>
    internal static (int Room, int Floor)? DungeonBoss()
    {
        int dung = cur_palace_index_x2 >> 1, room = (byte)kDungMap_Tab25[dung];
        return HasDungeonCompass && kDungMap_Tab28[dung] >= 0 && (Get_save_dung_info(room) & 0x800) == 0 ? (room, (sbyte)kDungMap_Tab28[dung]) : null;
    }

    internal static bool HasDungeonMap => (link_dungeon_map & kUpperBitmasks[cur_palace_index_x2 >> 1]) != 0;
    private static bool HasDungeonCompass => (link_compass & kUpperBitmasks[cur_palace_index_x2 >> 1]) != 0;
}
