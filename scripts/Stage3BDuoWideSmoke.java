// Run after :app:compileDebugKotlin using Java source-file mode and Kotlin stdlib.
import com.bitprism16.ui.overlay.*;
class Stage3BDuoWideSmoke {
    static int checks;
    static void expect(boolean v, String msg) { if (!v) throw new AssertionError(msg); checks++; }
    static int pack(int w,int h) {return (w<<16)|h;}
    public static void main(String[] args) {
        var c=DuoPrimaryFrame.Companion;
        expect(c.unpack("GBA",0)==null,"not yet published");
        var orig=c.unpack("GBA",pack(240,160));
        var wide=c.unpack("GBA",pack(284,160));
        expect(orig.getWidth()==240 && orig.getHeight()==160 && orig.getAspectRatio()==1.5f,"GBA native original");
        expect(wide.getWidth()==284 && wide.getHeight()==160 && Math.abs(wide.getAspectRatio()-1.775f)<.001f,"real wide dimensions");
        expect(c.unpack("GBA",pack(3840,2160))==null,"not fake UHD geometry");
        expect(c.unpack("GBA",pack(284,144))==null,"invalid dimensions");
        expect(c.originalAspect("GBA")==1.5f,"fallback is original");
        for(String system:new String[]{"GB","GBC"}) {
            expect(c.unpack(system,pack(160,144)).getAspectRatio()==c.originalAspect(system),"GB/C fixed");
            var wideGb=c.unpack(system,pack(256,144));
            expect(wideGb.getWidth()==256 && wideGb.getHeight()==144,system+" native wide pixels");
            expect(Math.abs(wideGb.getAspectRatio()-(16f/9f))<.001f,system+" true 16:9");
            expect(c.unpack(system,pack(284,160))==null,"wrong system Wide");
        }
        expect(c.unpack("NES",pack(284,160))==null,"NES geometry separate");
        for(String mode:new String[]{"auto","extended","4_3"}) expect(c.validWideMode(mode),"known ABI mode");
        expect(!c.validWideMode("force_stretch"),"unknown mode rejected");
        System.out.println("Stage 3B Duo primary geometry: "+checks+" checks passed");
    }
}
