// Run after :app:compileDebugKotlin using Java 17+ source-file mode; classpath:
// app/build/tmp/kotlin-classes/debug, kotlin-stdlib-2.1.10.jar, SDK platforms/android-35/android.jar.
import com.bitprism16.scanner.*;
import java.util.*;
import java.io.*;
import java.nio.file.*;

class Stage3BDuoLibrarySmoke {
    static int checks;
    static void expect(boolean v, String msg) { if (!v) throw new AssertionError(msg); checks++; }
    static ByteArrayInputStream stream(int n) { return new ByteArrayInputStream(new byte[]{1,2,(byte)n}); }

    public static void main(String[] args) throws Exception {
        var duo = DuoCartridge.INSTANCE;
        var id = new RomIdentifier(List.of());
        for (String p : List.of("GB","GBC","GBA")) {
            for (String ext : List.of(p,p.toLowerCase(Locale.ROOT))) {
                String name = "same.title." + ext;
                expect(p.equals(duo.system(name)), name);
                var result = id.identify(name, new byte[]{1,2,3});
                expect(p.equals(result.getSystem()) && result.getMatchedGame() == null, "handheld identity");
                expect("libgbaduo_plugin.so".equals(duo.launchPlugin(p,null,false,true)), "handheld route");
            }
        }
        expect(duo.system("test.gba.zip") == null && duo.system("game") == null,"extensions fail closed");
        expect(duo.launchPlugin("SNES",null,true,false).equals("libtest_prism_plugin.so"),"sandbox");
        expect(duo.launchPlugin("NES","nes_zelda_1",false,false).equals("libtriforge_plugin.so"),"native");
        expect(duo.launchPlugin("SNES","snes_zelda_alttp",false,true).equals("libbsnes_hd_plugin.so"),"bsnes");
        expect(duo.launchPlugin("NES",null,false,false).equals("libfceumm_prism_plugin.so"),"fds");
        var tmp = Files.createTempDirectory("stage3b-cartridge-test-");
        try {
            var a = duo.stage(stream(3),"GB",tmp.resolve("cache").toFile(),tmp.resolve("files").toFile());
            var b = duo.stage(stream(3),"GB",tmp.resolve("cache").toFile(),tmp.resolve("files").toFile());
            var c = duo.stage(stream(4),"GB",tmp.resolve("cache").toFile(),tmp.resolve("files").toFile());
            var d = duo.stage(stream(3),"GBC",tmp.resolve("cache").toFile(),tmp.resolve("files").toFile());
            expect(a.getFile().getName().endsWith(".gb"), "native suffix");
            expect(Arrays.equals(Files.readAllBytes(a.getFile().toPath()),new byte[]{1,2,3}), "native input bytes");
            expect(a.getSaveDir().getName().equals("039058c6f2c0cb492c533b0a4d14ef77cc0f78abccced5287d84a1a2011cfb81"),"hash actual bytes");
            expect(a.getSaveDir().equals(b.getSaveDir()) && !a.getFile().equals(b.getFile()),"same image reuses save only");
            expect(!a.getSaveDir().equals(c.getSaveDir()),"different content separates save");
            expect(!a.getSaveDir().equals(d.getSaveDir()),"different systems separate save");
            try {
                duo.stage(new ByteArrayInputStream(new byte[0]),"GBA",tmp.resolve("cache").toFile(),tmp.resolve("files").toFile());
                throw new AssertionError("empty cartridge accepted");
            } catch (IllegalArgumentException ex) { expect(true,"empty rejected"); }
            try (var dir = Files.list(a.getFile().toPath().getParent())) { expect(dir.count() == 4, "failed copy cleaned up"); }
        } finally {
            try (var paths = Files.walk(tmp)) {
                for (var p : paths.sorted(Comparator.reverseOrder()).toList()) Files.delete(p);
            }
        }
        System.out.println("Stage 3B Android routing + staging: " + checks + " checks passed");
    }
}
