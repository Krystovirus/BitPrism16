import com.bitprism16.dualscreen.*;
import kotlin.collections.CollectionsKt;
import java.nio.file.*;
import java.util.*;
import java.io.*;

public class MdHud {
    static void check(boolean ok,String msg){ if(!ok) throw new AssertionError(msg); }
    static List<String> lines;
    static MdProfile find(String sha) {
        return MdProfile.Companion.resolve(sha,CollectionsKt.asSequence(lines));
    }
    static MdStats read(String reader, byte[] snapshot){
        return MdTelemetry.INSTANCE.decode(reader,snapshot);
    }
    public static void main(String[] args) throws Exception {
        lines=Files.readAllLines(Path.of("app/src/main/assets/db/md_companions.tsv"));
        var live=new HashSet<String>();
        var ids=new HashSet<String>();
        var hashes=new HashSet<String>();
        var readers=new HashSet<String>();
        for(String line:lines) {
            if(line.startsWith("#"))continue;
            String[] parts=line.split("\t");
            check(ids.add(parts[0]),"duplicate profile");
            for(String sha:parts[3].split(",")) {
                check(sha.matches("[0-9a-f]{40}")&&hashes.add(sha),"hash "+sha);
                MdProfile p=find(sha);
                check(p!=null && p.getId().equals(parts[0]),"lookup");
                check(!p.getButtons().isEmpty()||p.getReader()!=null,"empty profile");
                for(var b:p.getButtons())check(Set.of("A","B","C","X","Y","Z","Start","Mode").contains(b.getFirst())&&!b.getSecond().isBlank(),"key");
                if(p.getReader()!=null){live.add(sha);readers.add(p.getReader());}
            }
            if(!parts[2].equals("-"))for(String sha:parts[2].split(","))check(live.contains(sha),"live key");
        }
        check(find("0".repeat(40))==null,"unknown");
        check(live.size()==20 && readers.size()==19,"expected live readers");
        var random=new Random(7);
        byte[] buf=new byte[65536];
        for(String id:readers) {
            check(read(id,null)==null&&read(id,new byte[100])==null&&read(id,new byte[65536])==null,id);
            for(int i=0;i<100;i++){random.nextBytes(buf);read(id,buf);}
        }
        Arrays.fill(buf,(byte)0);
        buf[0xf600]=12;buf[0xd000]=1;buf[0xd040]=33;
        buf[0xfe20]=1;buf[0xfe21]=2;buf[0xfe12]=3;
        buf[0xa400]=1;buf[0]=32;
        var sonic=read("sonic_1",buf);
        check(sonic.getValues().get(0).getSecond().equals("258"),"big endian");
        check(sonic.getTerrain().get(12).charAt(32)=='#',"cell map");
        buf[0xf600]=4;
        check(read("sonic_1",buf)==null,"title screen");
        check(read("sk",buf)==null && read("sk2",buf)==null,"lock on");
        buf[0xf600]=12;buf[0xb000]=1;buf[0xffd8]=(byte)128;
        check(read("sk2",buf)!=null && read("sonic_2",buf)==null,"Knuckles solo flag");
        buf[0xffd8]=0;
        check(read("sk2",buf)==null && read("sonic_2",buf)!=null,"Sonic solo flag");
        System.out.printf("PASS profiles=%d hashes=%d readers=%d live=%d%n",ids.size(),hashes.size(),readers.size(),live.size());
        var seen=new TreeMap<String,int[]>();
        for(String arg:args)try(var files=Files.list(Path.of(arg))){
            for(Path path:files.filter(p->p.toString().endsWith(".bin")).toList()){
                String sha=path.getFileName().toString().split("-")[1].substring(0,40);
                var p=find(sha);
                check(p!=null,"missing "+sha);
                if(p.getReader()==null)continue;
                int[] counts=seen.computeIfAbsent(p.getId()+"-"+sha.substring(0,5),k->new int[3]);
                try(InputStream in=Files.newInputStream(path)){
                    while(in.readNBytes(buf,0,65536)==65536){
                        counts[0]++;
                        var stats=read(p.getReader(),buf);
                        if(stats!=null){
                            counts[1]++;
                            if(stats.getTerrain()!=null)counts[2]++;
                        }
                    }
                }
            }
        }
        for(var e:seen.entrySet())System.out.println(e.getKey()+" "+Arrays.toString(e.getValue()));
        if(args.length>0){
            check(seen.size()==live.size(),"missing snapshots");
            check(seen.values().stream().allMatch(c->c[1]>0&&c[1]<c[0]),"never entered or left play");
            check(seen.values().stream().filter(c->c[2]>0).count()==5,"terrain");
        }
    }
}
