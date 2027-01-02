import com.bitprism16.scanner.DuoCartridge;
import java.io.*;
import java.util.zip.*;
import java.nio.file.*;
import java.util.*;

public class MdRouting {
    static final DuoCartridge c = DuoCartridge.INSTANCE;
    static String key(File root, byte[] data, boolean zip) {
        return c.withRom(new ByteArrayInputStream(data), zip, root, (entry, stream) -> {
            if (zip && !"Sonic.bin".equals(entry)) throw new AssertionError(entry);
            var cart = c.stage(stream, "MD", root, root);
            if (!cart.getFile().getName().matches("cart-[a-zA-Z0-9_-]+[.]md")) throw new AssertionError();
            if (!cart.getFile().delete()) throw new AssertionError();
            return cart.getSaveDir().getName();
        });
    }
    public static void main(String[] args) throws Exception {
        File root=Files.createTempDirectory("md-routes").toFile();
        try {
            byte[] data=new byte[1048576];
            new Random(72).nextBytes(data);
            String direct=key(root,data,false);
            var bytes=new ByteArrayOutputStream();
            try(var zip=new ZipOutputStream(bytes)){
                zip.putNextEntry(new ZipEntry("../../Sonic.bin"));
                zip.write(data);
            }
            if (!key(root,bytes.toByteArray(),true).equals(direct)) throw new AssertionError();
            data[1]^=1;
            if (key(root,data,false).equals(direct)) throw new AssertionError();
            System.out.println("PASS player handoff token, raw/ZIP identity, one-byte revision change");
        } finally {
            try(var paths=Files.walk(root.toPath())){
                for(var path:paths.sorted(Comparator.reverseOrder()).toList()) Files.delete(path);
            }
        }
    }
}
