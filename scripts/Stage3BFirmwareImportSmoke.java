import com.bitprism16.firmware.FirmwareStore;
import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.Comparator;

/** No real firmware is used: all input consists of generated filler bytes. */
public class Stage3BFirmwareImportSmoke {
    private static int checks;
    private static void check(boolean ok) { checks++; if (!ok) throw new AssertionError("check " + checks); }
    private static byte[] filler(int length, int value) { byte[] b = new byte[length]; Arrays.fill(b, (byte)value); return b; }
    private static void put(File root, FirmwareStore.Slot slot, String name, byte[] bytes) throws IOException {
        FirmwareStore.install(root, slot, name, new ByteArrayInputStream(bytes));
    }
    private static void reject(File root, FirmwareStore.Slot slot, String name, byte[] bytes) throws IOException {
        try { put(root, slot, name, bytes); throw new AssertionError("accepted malformed import"); }
        catch (IOException expected) { checks++; }
    }
    public static void main(String[] args) throws Exception {
        for (FirmwareStore.Slot slot : FirmwareStore.Slot.values()) {
            boolean optional = java.util.Set.of("DSP1","DSP1B","DSP2","DSP4","CX4","ST010","TGD","SGB1","SGB2").contains(slot.name());
            check(slot.hasBuiltInSupport()==optional);
        }
        Path directory = Files.createTempDirectory("bp-firmware-smoke-");
        File root = directory.toFile();
        try {
            int[] lengths = {8192,8192,8192,8192,8192,53248,53248,163840,3072,256,256,32768,32,8192};
            FirmwareStore.Slot[] slots = FirmwareStore.Slot.values();
            check(slots.length == lengths.length);
            check(FirmwareStore.requestedSlots("Missing or invalid local SNES firmware: dsp1b.rom; sgb-cart.gb; Mapper 562 requires firmware/tgd-window.bin").equals(java.util.List.of(FirmwareStore.Slot.DSP1B,FirmwareStore.Slot.SGB_CART,FirmwareStore.Slot.TGD)));
            check(FirmwareStore.requestedSlots("generic failure").isEmpty());
            for (int i = 0; i < slots.length; i++) {
                FirmwareStore.Slot slot = slots[i]; int length = lengths[i];
                check(!FirmwareStore.isInstalled(root, slot));
                check(slot.acceptsName(slot.fileName));
                byte[] original = filler(length, 44);
                reject(root, slot, "../" + slot.fileName, original);
                reject(root, slot, "C:\\" + slot.fileName, original);
                reject(root, slot, null, original);
                reject(root, slot, "unlisted.bin", original);
                reject(root, slot, slot.fileName, filler(length - 1, 55));
                check(!FirmwareStore.isInstalled(root, slot));
                put(root, slot, slot.fileName, original);
                check(FirmwareStore.isInstalled(root, slot));
                Path file = directory.resolve((slot == FirmwareStore.Slot.FDS_BIOS ? "saves/" : "saves/firmware/") + slot.fileName);
                check(Arrays.equals(original, Files.readAllBytes(file)));
                reject(root, slot, slot.fileName, filler(length - 1, 99));
                check(Arrays.equals(original, Files.readAllBytes(file)));
                if (slot != FirmwareStore.Slot.SGB_CART && slot != FirmwareStore.Slot.TGD) reject(root, slot, slot.fileName, filler(length + 1, 9));
                check(Arrays.equals(original, Files.readAllBytes(file)));
            }
            put(root, FirmwareStore.Slot.TGD, "TGD-WINDOW.BIN", filler(2048, 6));
            reject(root, FirmwareStore.Slot.TGD, "tgd-window.bin", filler(2049, 6));
            reject(root, FirmwareStore.Slot.TGD, "tgd-window.bin", filler(33, 6));
            check(Files.size(directory.resolve("saves/firmware/tgd-window.bin")) == 2048);
            put(root, FirmwareStore.Slot.SGB_CART, "Local Test.GBC", filler(8388608, 21));
            reject(root, FirmwareStore.Slot.SGB_CART, "Local Test.GBC", filler(8388609, 10));
            reject(root, FirmwareStore.Slot.SGB_CART, "Local Test.gba", filler(32768, 3));
            check(Files.size(directory.resolve("saves/firmware/sgb-cart.gb")) == 8388608);
            put(root, FirmwareStore.Slot.DSP1, "DSP1.BIN", filler(8192, 77));
            check(Files.readAllBytes(directory.resolve("saves/firmware/dsp1.rom"))[0] == 77);
            try (var files = Files.list(directory.resolve("saves/firmware"))) { check(files.count() == slots.length - 1); }
            check(FirmwareStore.requestedSlots("FDS BIOS ROM image missing!\n").equals(java.util.List.of(FirmwareStore.Slot.FDS_BIOS)));
            check(FirmwareStore.requestedSlots("Error reading FDS BIOS ROM image.\n").equals(java.util.List.of(FirmwareStore.Slot.FDS_BIOS)));
            check(FirmwareStore.requestedSlots("FDS BIOS ROM image missing!\nError reading FDS BIOS ROM image.\n").size() == 1);
            check(FirmwareStore.requestedSlots("FDS BIOS image (disksys.rom) missing").equals(java.util.List.of(FirmwareStore.Slot.FDS_BIOS)));
            check(FirmwareStore.requestedSlots("Error reading FDS BIOS image (disksys.rom)").equals(java.util.List.of(FirmwareStore.Slot.FDS_BIOS)));
            Path existingFds = directory.resolve("saves/disksys.rom");
            check(!Files.exists(directory.resolve("saves/firmware/disksys.rom")));
            byte[] existingBytes = filler(8192, 64);
            Files.write(existingFds, existingBytes);
            check(FirmwareStore.isInstalled(root, FirmwareStore.Slot.FDS_BIOS));
            reject(root, FirmwareStore.Slot.FDS_BIOS, "BIOS.rom", filler(8192, 67));
            reject(root, FirmwareStore.Slot.FDS_BIOS, "disksys.bin", filler(8192, 67));
            reject(root, FirmwareStore.Slot.FDS_BIOS, "DISKSYS.ROM", filler(8193, 67));
            check(Arrays.equals(existingBytes, Files.readAllBytes(existingFds)));
            put(root, FirmwareStore.Slot.FDS_BIOS, "DISKSYS.ROM", filler(8192, 79));
            check(Files.readAllBytes(existingFds)[0] == 79);
            try (var files = Files.list(directory.resolve("saves"))) { check(files.count() == 2); }
            System.out.println("Firmware import smoke PASS: " + checks + " checks; synthetic input only");
        } finally {
            try (var files = Files.walk(directory)) {
                for (Path p : files.sorted(Comparator.reverseOrder()).toList()) Files.deleteIfExists(p);
            }
        }
    }
}
