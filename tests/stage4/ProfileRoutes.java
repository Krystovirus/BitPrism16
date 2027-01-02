import com.bitprism16.dualscreen.*;
import kotlin.collections.CollectionsKt;
import java.io.*;
import java.util.*;
import java.nio.file.*;

public class ProfileRoutes {
    // Run in a temporary directory with paths to known ROMs grouped by system.
    public static void main(String[] args) throws Exception {
        var base=Path.of("app/src/main/assets/db");
        var md=Files.readAllLines(base.resolve("md_companions.tsv"));
        var ns=Files.readAllLines(base.resolve("companion_revisions.tsv"));
        int controllers=0,live=0,nintendo=0;
        var ids=new HashSet<String>();
        for(String system:List.of("MD","NES","SNES")) {
            try(var source=Files.list(Path.of(args[0],system))) {
                for(Path f:source.toList()) {
                    if(system.equals("MD")) {
                        var profile=MdProfile.Companion.identify(f.toFile(),CollectionsKt.asSequence(md));
                        if(profile==null) continue;
                        if(profile.getReader()!=null) live++; else controllers++;
                    } else {
                        var bytes=Files.readAllBytes(f);
                        var route=CompanionRevision.INSTANCE.find(system,bytes,CollectionsKt.asSequence(ns));
                        if(route==null)continue;
                        nintendo++;ids.add(route);
                        if(CompanionRevision.INSTANCE.find(system.equals("SNES")?"NES":"SNES",bytes,CollectionsKt.asSequence(ns))!=null)
                            throw new AssertionError("cross-system match");
                        bytes[bytes.length-1]^=1;
                        if(CompanionRevision.INSTANCE.find(system,bytes,CollectionsKt.asSequence(ns))!=null)
                            throw new AssertionError("modified contents accepted");
                    }
                }
            }
        }
        System.out.printf("MD live=%d controls-only=%d NES/SNES files=%d profiles=%d%n",live,controllers,nintendo,ids.size());
    }
}
