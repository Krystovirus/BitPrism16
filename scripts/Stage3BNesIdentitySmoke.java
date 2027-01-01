// SPDX-License-Identifier: GPL-3.0-only
// Run with the app's compiled Kotlin classes, Kotlin stdlib and Android SDK jar on JVM classpath.
import com.bitprism16.scanner.*;
import java.util.*;
import java.nio.file.*;
import java.security.*;
public final class Stage3BNesIdentitySmoke {
    static void expect(RomIdentification r,MatchTier tier,String id) {
        if(r.getMatchTier()!=tier || !Objects.equals(id,r.getMatchedGame()==null?null:r.getMatchedGame().getId()))
            throw new AssertionError(r.toString());
    }
    static byte[] own() {
        byte[] b=new byte[16+16384+8192]; b[0]=78;b[1]=69;b[2]=83;b[3]=0x1a;b[4]=1;b[5]=1;
        b[16]=0x4c;b[17]=0;b[18]=(byte)0xc0;
        for(int p: new int[]{0x3ffa,0x3ffc,0x3ffe}) b[16+p+1]=(byte)0xc0;
        return b;
    }
    static GameDbEntry entry(String id,String alias,String hash,NesSignature s) {
        return new GameDbEntry(id,alias,"NES","emulator","fceumm",null,Set.of(hash),List.of(),List.of(s),List.of(alias));
    }
    public static void main(String[] args) throws Exception {
        byte[] original=args.length==0?own():Files.readAllBytes(Path.of(args[0]));
        if(original.length!=24592)throw new AssertionError("expected complete NROM-128 cartridge");
        String hash=HexFormat.of().formatHex(MessageDigest.getInstance("SHA-1").digest(Arrays.copyOfRange(original,16,original.length)));
        byte[] mod=original.clone();mod[17]^=0x44;
        NesSignature nrom=new NesSignature(0,16384,8192,false);
        GameDbEntry known=entry("known","known fixture",hash,nrom);
        RomIdentifier db=new RomIdentifier(List.of(known));
        expect(db.identify("unrelated.nes",original),MatchTier.EXACT_HASH,"known");
        expect(db.identify("unrelated.nes",mod),MatchTier.UNMATCHED,null);
        expect(db.identify("Known Fixture (RU).nes",mod),MatchTier.HEADER_OR_SIGNATURE,"known");
        byte[] otherMapper=mod.clone();otherMapper[6]=0x20;
        expect(db.identify("Known Fixture (RU).nes",otherMapper),MatchTier.FUZZY_NAME,"known");
        expect(db.identify("unrelated.nes",otherMapper),MatchTier.UNMATCHED,null);
        RomIdentifier multi=new RomIdentifier(List.of(known,entry("second","second fixture","nonmatching",nrom)));
        expect(multi.identify("unrelated.nes",mod),MatchTier.UNMATCHED,null);
        expect(multi.identify("Second Fixture (RU).nes",mod),MatchTier.HEADER_OR_SIGNATURE,"second");
        // Matches the layout of the low-capacity NROM test; must not acquire Battle City's identity by size.
        RomIdentifier sample=new RomIdentifier(List.of(entry("nes_battle_city","battle city","nonmatching",nrom)));
        expect(sample.identify("QA-NROM-geometric.nes",original),MatchTier.UNMATCHED,null);
        System.out.println("PASS: 8 exact/alias/fuzzy/unknown NROM identity cases; complete cartridge, no commercial input.");
    }
}
