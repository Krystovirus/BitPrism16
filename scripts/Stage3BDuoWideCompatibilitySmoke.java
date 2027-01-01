// Run after :app:compileDebugKotlin using Java source mode and Kotlin stdlib.
import com.bitprism16.scanner.*;
import java.util.*;
import java.nio.file.*;
class Stage3BDuoWideCompatibilitySmoke {
    static int checks;
    static void expect(boolean v,String msg){if(!v)throw new AssertionError(msg);checks++;}
    public static void main(String[] args)throws Exception {
        var c=DuoWideCompatibility.Companion;
        var db=c.fromCsv(Files.readString(Path.of("app/src/main/assets/db/duo_wide_compatibility.csv")));
        expect(db.getEntries().size()==122,"all user rows");
        int[][] counts={{8,6,16},{11,2,7},{18,16,38}};
        String[] platforms={"GB","GBA","GBC"};
        var recs=DuoWideCompatibility.Recommendation.values();
        for(int p=0;p<platforms.length;p++){
            String sys=platforms[p];
            for(int r=0;r<recs.length;r++){
                var rec=recs[r];
                long n=db.getEntries().stream().filter(e->e.getSystem().equals(sys)&&e.getRecommendation()==rec).count();
                expect(n==counts[p][r],sys+" "+rec+" count "+n);
            }
        }
        for(var e:db.getEntries()){
            expect(db.find(e.getSystem(),e.getTitle()+"."+e.getSystem().toLowerCase(Locale.ROOT))==e,"exact title");
            expect(db.find(e.getSystem(),e.getTitle().toUpperCase(Locale.ROOT)+"."+e.getSystem())==e,"case insensitive");
            expect(db.find(e.getSystem(),e.getTitle()+" (USA)."+e.getSystem())==null,"region not stripped");
            expect(db.find(e.getSystem(),e.getTitle()+"X."+e.getSystem())==null,"no fuzzy");
            String expected=e.getRecommendation()==DuoWideCompatibility.Recommendation.ENABLE?"extended":"auto";
            expect(c.runtimeMode("auto",e).equals(expected),"auto policy");
            expect(c.runtimeMode("4_3",e).equals("4_3"),"manual original always");
            expect(c.runtimeMode("extended",e).equals("extended"),"manual wide always");
        }
        expect(db.find("GBA","Grand Theft Auto Advance (рус.).GBA")!=null,"specified translation");
        expect(db.find("GBA","Grand Theft Auto Advance.gba")==null,"unknown release");
        expect(db.find("GB","Metal Slug Advance.gb")==null,"wrong system");
        expect(db.find("GBA","Metal Slug Advance.gbc")==null,"wrong extension");
        expect(db.find("GBC","Rayman.gbc").getRecommendation()==DuoWideCompatibility.Recommendation.DISABLE,"negative match");
        expect(db.find("GBC","Rayman 2.gbc")==null,"partial no match");
        expect(c.runtimeMode("auto",null).equals("auto"),"unknown delegates native marker");
        expect(c.runtimeMode("extended",null).equals("extended"),"unknown manual preview");
        expect(c.runtimeMode("4_3",null).equals("4_3"),"unknown manual original");
        expect(c.preferenceKey("GB","a".repeat(64)).equals("GB/"+"a".repeat(64)),"content key");
        expect(!c.preferenceKey("GB","a".repeat(64)).equals(c.preferenceKey("GBC","a".repeat(64))),"platform separated");
        expect(c.preferenceKey("GB","fake")==null,"no filename keys");
        var duplicate=c.fromCsv("index,Система,Игра,Результат,Широкий экран,Что видно по краям\n"
           +"1,GB,Same,Хорошо,Включать,\"notes, \"\"quoted\"\"\"\n"
           +"2,GB,Same,Мусор по краям,Выключить,other");
        expect(duplicate.getEntries().size()==2,"CSV escaped quotes parse");
        expect(duplicate.getEntries().get(0).getEdges().equals("notes, \"quoted\""),"escaped notes intact");
        expect(duplicate.find("GB","Same.gb")==null,"ambiguous fail closed");
        System.out.println("Stage 3B table compatibility: "+checks+" checks passed");
    }
}
