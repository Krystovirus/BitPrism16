package com.bitprism16.firmware;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.Locale;

/** Fixed, local-only slots shared by the Android importer and the native cores. */
public final class FirmwareStore {
    private FirmwareStore() {}

    public enum Slot {
        DSP1("dsp1.rom", 8192), DSP1B("dsp1b.rom", 8192), DSP2("dsp2.rom", 8192),
        DSP3("dsp3.rom", 8192), DSP4("dsp4.rom", 8192),
        ST010("st010.rom", 53248), ST011("st011.rom", 53248), ST018("st018.rom", 163840),
        CX4("cx4.rom", 3072), SGB1("sgb_boot.bin", 256), SGB2("sgb2_boot.bin", 256),
        SGB_CART("sgb-cart.gb", 32768, 8388608),
        TGD("tgd-window.bin", 32, 2048), FDS_BIOS("disksys.rom", 8192);

        public final String fileName;
        private final int first;
        private final int second;
        Slot(String fileName, int size) { this(fileName, size, size); }
        Slot(String fileName, int first, int second) {
            this.fileName = fileName;
            this.first = first;
            this.second = second;
        }
        public boolean hasBuiltInSupport() {
            return this == DSP1 || this == DSP1B || this == DSP2 || this == DSP4
                    || this == CX4 || this == ST010 || this == TGD || this == SGB1 || this == SGB2;
        }
        public String sizeDescription() {
            if (first == second) return first + " B";
            if (this == SGB_CART) return "32 KiB–8 MiB";
            return first + " / " + second + " B";
        }
        public boolean acceptsSize(long size) {
            return this == SGB_CART ? size >= first && size <= second
                    : size == first || size == second;
        }
        public boolean acceptsName(String name) {
            if (name == null || name.indexOf('/') >= 0 || name.indexOf('\\') >= 0 || name.indexOf('\0') >= 0) return false;
            String normalized = name.toLowerCase(Locale.ROOT);
            if (this == SGB_CART) return (normalized.endsWith(".gb") && normalized.length() > 3)
                    || (normalized.endsWith(".gbc") && normalized.length() > 4);
            if (normalized.equals(fileName)) return true;
            // Some legitimate dumps use .bin instead of .rom. The selected slot still fixes the output name.
            return this != FDS_BIOS && fileName.endsWith(".rom") && normalized.equals(fileName.substring(0, fileName.length() - 3) + "bin");
        }
    }

    /** Convert a native launch diagnostic to explicit slots; never display or use a raw message as a path. */
    public static java.util.List<Slot> requestedSlots(String diagnostic) {
        java.util.List<Slot> slots = new java.util.ArrayList<>();
        if (diagnostic == null) return slots;
        for (Slot slot : Slot.values()) {
            if (diagnostic.contains(slot.fileName) || (slot == Slot.FDS_BIOS &&
                    (diagnostic.contains("FDS BIOS ROM image missing!") ||
                     diagnostic.contains("Error reading FDS BIOS ROM image.")))) slots.add(slot);
        }
        return slots;
    }

    private static File directory(File filesDir, Slot slot) throws IOException {
        File root = filesDir.getCanonicalFile();
        // FCEUmm has always looked for disksys.rom directly in the saves directory.
        // Preserve already-installed user BIOS files at that exact location.
        File saves = new File(root, "saves");
        File dir = slot == Slot.FDS_BIOS ? saves : new File(saves, "firmware");
        // Never follow a redirected directory outside the app's fixed storage location.
        if (!dir.getCanonicalFile().equals(dir)) throw new IOException("Invalid firmware directory");
        return dir;
    }

    public static boolean isInstalled(File filesDir, Slot slot) {
        try {
            File file = new File(directory(filesDir, slot), slot.fileName);
            return !Files.isSymbolicLink(file.toPath()) && file.isFile() && slot.acceptsSize(file.length());
        } catch (IOException ignored) {
            return false;
        }
    }

    /** The caller owns the stream. No provider name is used as a path. Failed imports preserve the old file. */
    public static void install(File filesDir, Slot slot, String providerName, InputStream input) throws IOException {
        if (slot == null || !slot.acceptsName(providerName)) throw new IOException("Unexpected file name");
        if (input == null) throw new IOException("Cannot open file");
        File dir = directory(filesDir, slot);
        if (!dir.isDirectory() && !dir.mkdirs() && !dir.isDirectory()) throw new IOException("Cannot create firmware directory");
        File target = new File(dir, slot.fileName);
        if (Files.isSymbolicLink(target.toPath())) throw new IOException("Invalid firmware target");
        File pending = File.createTempFile(".firmware-", ".tmp", dir);
        try {
            long count = 0;
            byte[] buffer = new byte[8192];
            try (FileOutputStream out = new FileOutputStream(pending)) {
                int n;
                while ((n = input.read(buffer, 0, (int) Math.min(buffer.length, slot.second - count + 1))) != -1) {
                    if (n <= 0) throw new IOException("Invalid input stream");
                    count += n;
                    if (count > slot.second) throw new IOException("Unexpected file length; expected " + slot.sizeDescription());
                    out.write(buffer, 0, n);
                }
                if (!slot.acceptsSize(count)) throw new IOException("Unexpected file length; expected " + slot.sizeDescription());
                out.getFD().sync();
            }
            // Both paths are on one app-private filesystem. Refuse rather than perform a non-atomic overwrite.
            Files.move(pending.toPath(), target.toPath(), StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
        } finally {
            if (pending.exists()) pending.delete();
        }
    }
}
