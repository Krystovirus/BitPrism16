import com.bitprism16.scanner.DuoCartridge;
import java.io.*;
import java.util.*;
import java.nio.file.*;
import java.util.zip.*;
public class Carts {
 public static void main(String[] args)throws Exception {
    File tmp=Files.createTempDirectory("stage4").toFile();
    var c=DuoCartridge.INSTANCE;
    var counts=new TreeMap<String,Integer>();
    int archives=0;
    for(String folder:"megadrive mastersystem gamegear gb gbc gba nes snes".split(" ")){
      String expected=switch(folder){case "megadrive"->"MD";case "mastersystem"->"SMS";case "gamegear"->"GG";default->folder.toUpperCase();};
      try(var stream=Files.walk(Path.of(args[0],folder))){
        for(Path path:stream.filter(Files::isRegularFile).toList()){
          String name=path.getFileName().toString();
          boolean zip=name.toLowerCase().endsWith(".zip");
          if(!zip && c.system(name)==null) continue;
          if(zip)archives++;
          try(InputStream in=Files.newInputStream(path)){
            c.withRom(in,zip,tmp,(entry,data)->{
                String fn=entry==null?name:entry;
                String system=c.system(fn);
                if(system==null && (expected.equals("NES")||expected.equals("SNES"))){
                    if(c.readBounded(data).length==0) throw new AssertionError(fn);
                } else {
                    if(!expected.equals(system))throw new AssertionError(fn);
                    var staged=c.stage(data,system,tmp,tmp);
                    if(!staged.getFile().delete())throw new AssertionError(fn);
                    if("MD SMS GG".contains(system)&&!"libsega_plugin.so".equals(c.launchPlugin(system,null,false,false)))throw new AssertionError(fn);
                }
                counts.merge(expected,1,Integer::sum);
                return true;
            });
          }
        }
      }
    }
    for(int count:new int[]{0,2}){
        var bytes=new ByteArrayOutputStream();
        try(var z=new ZipOutputStream(bytes)){
            for(int i=0;i<count;i++){z.putNextEntry(new ZipEntry(i+".gg"));z.write(1);z.closeEntry();}
        }
        try{c.withRom(new ByteArrayInputStream(bytes.toByteArray()),true,tmp,(entry,data)->true);throw new AssertionError("ambiguous ZIP");}
        catch(NoSuchElementException|IllegalArgumentException ok){}
    }
    try(var files=Files.walk(tmp.toPath())){
        for(var path:files.sorted(Comparator.reverseOrder()).toList()){
            if(!Files.isDirectory(path))throw new AssertionError("temporary file left behind");
            Files.delete(path);
        }
    }
    System.out.println("PASS "+counts+" ZIP="+archives);
 }
}