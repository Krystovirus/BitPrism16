using Triforge.Zelda2;
using Triforge.Classic;
using System.Security.Cryptography;
using System.Runtime.InteropServices;
using System.Diagnostics;
static class Program {
 static string H(ReadOnlySpan<byte> b) => Convert.ToHexString(SHA256.HashData(b))[..16];
 static void Must(bool v, string s) {if(!v)throw new Exception(s);}
 static void Main(string[] args) {
 if(args.Length==0 || args[0]=="synthetic"){Synthetic();return;}
 var rom=File.ReadAllBytes(args[0]); Must(rom.AsSpan(0,4).SequenceEqual("NES\x1a"u8),"iNES");
 int at=16+((rom[6]&4)!=0?512:0), prgSize=rom[4]*16384, chrSize=rom[5]*8192;
 var nes = new Triforge.RomData.NesRom(rom);
 Must(nes.Sha1==Convert.ToHexString(SHA1.HashData(rom.AsSpan(at,prgSize+chrSize))),"ROM identity exact framework SHA1");
 Must(nes.Version?.Game==Triforge.RomData.ZeldaGameId.Zelda2 && nes.CanRunZelda2Hooks,"Not a supported native Zelda II executable/profile.");
 Must(nes.ExecutablePrg.AsSpan().SequenceEqual(rom.AsSpan(at,prgSize)),"raw executable is the supplied program, never rearranged");
 if (args.Length > 0) {
   var mutated = (byte[])rom.Clone(); mutated[at + 5 * 0x4000 + 0x26A0] ^= 0x80;
   var unverified = new Triforge.RomData.NesRom(mutated); Must(!unverified.CanRunZelda2Hooks, "unvalidated code refused by native hook matcher");
 }
 var g=new Zelda2Game(nes.Prg,nes.Chr,null,44100,nes.ExecutablePrg);
 var pic=new ClassicPicture{CapturePrismLayers=true,Modern=true};pic.Shape(64);
 int frames=args.Length>1?int.Parse(args[1]):300;var audio=new short[735*2];
 var script=new Dictionary<int,ClassicButtons>();
 if(args.Length>2)foreach(var row in File.ReadLines(args[2])){var f=row.Split(' ',StringSplitOptions.RemoveEmptyEntries);if(f.Length==0||f[0][0]=='#')continue; int first=int.Parse(f[0]), count=int.Parse(f[1]); var btn=Enum.Parse<ClassicButtons>(f[2],true);for(int n=0;n<count;n++)script[first+n]=btn;}
 bool deep=Environment.GetEnvironmentVariable("BP_TEST_EVERY_FRAME")=="1";
 string? savePath=Environment.GetEnvironmentVariable("BP_TAKE_STATE"), loadPath=Environment.GetEnvironmentVariable("BP_GIVE_STATE");
 int stateAt=int.TryParse(Environment.GetEnvironmentVariable("BP_STATE_FRAME"),out int sf)?sf:1690;
 using var videoHash=IncrementalHash.CreateHash(HashAlgorithmName.SHA256); using var audioHash=IncrementalHash.CreateHash(HashAlgorithmName.SHA256);
 using var stateHash=IncrementalHash.CreateHash(HashAlgorithmName.SHA256);using var panelHash=IncrementalHash.CreateHash(HashAlgorithmName.SHA256);
 int panelCount=0;bool deepDump=Environment.GetEnvironmentVariable("BP_TEST_TRACE")=="1";
 bool played=false; int firstPlay=-1;var sw=Stopwatch.StartNew();
 Console.WriteLine($"INPUT banks={g.Code.UsesStage3BBanks} prg={H(rom.AsSpan(at,prgSize))} mapper={(rom[6]>>4)|(rom[7]&0xf0)}");
 for(int n=0;n<frames;n++){g.Frame(script.GetValueOrDefault(n));g.Sound(audio,735,2);
 if(n==stateAt && (savePath!=null || loadPath!=null)){
  Must(g.CanSave,"save frame required");g.Save();
  if(loadPath!=null)Must(g.GiveState(File.ReadAllBytes(loadPath),false),"state compatibility restore");
  if(savePath!=null)File.WriteAllBytes(savePath,g.TakeState()??throw new Exception("No state"));
 }
 if(g.Playing && !played){played=true;firstPlay=n;}
 if(deep || n%30==0 || n==frames-1){
 g.Draw(pic);var r=g.Code.R;
 if(deep){
   if(n>=stateAt || (savePath==null && loadPath==null)){
   videoHash.AppendData(MemoryMarshal.AsBytes(pic.Pixels.AsSpan()));audioHash.AppendData(MemoryMarshal.AsBytes(audio.AsSpan()));
   stateHash.AppendData(r.AsSpan(0,0x100));stateHash.AppendData(r.AsSpan(0x200));stateHash.AppendData(g.Code.Kept);
   if(g.Panel is {} pa){panelCount++; int[] fields=new int[]{pa.Hearts,pa.Magic,pa.Attack,pa.MagicLevel,pa.LifeLevel,pa.Rupees,pa.Keys,pa.Bombs,pa.MapId,BitConverter.SingleToInt32Bits(pa.MapX),BitConverter.SingleToInt32Bits(pa.MapY)};
   panelHash.AppendData(MemoryMarshal.AsBytes(fields.AsSpan())); if(pa.Map is {} map)panelHash.AppendData(MemoryMarshal.AsBytes(map.Pixels.AsSpan()));}
   }
   if(!deepDump && n%30!=0&&n!=frames-1)continue;
 }
 Console.WriteLine($"{n} mode={r[0x736]} sub={r[0x73d]} ingame={g.Playing} file={g.File} bank={g.Code.Bank} rgb={H(MemoryMarshal.AsBytes(pic.Pixels.AsSpan()))} audio={H(MemoryMarshal.AsBytes(audio.AsSpan()))} ram={H(r.AsSpan(0x200))} keep={H(g.Code.Kept)} panel={(g.Panel!=null)}");}}
 if(deep)Console.WriteLine($"DEEP video={Convert.ToHexString(videoHash.GetHashAndReset())} audio={Convert.ToHexString(audioHash.GetHashAndReset())} ram={Convert.ToHexString(stateHash.GetHashAndReset())} panel={Convert.ToHexString(panelHash.GetHashAndReset())} panelFrames={panelCount}");
 if(args.Length>4 && args[4]!="-" && g.Panel?.Map is {} mp){var rb=MemoryMarshal.AsBytes(mp.Pixels.AsSpan());using var f=File.Create(args[4]);f.Write(System.Text.Encoding.ASCII.GetBytes($"P6\n{mp.Width} {mp.Height}\n255\n"));for(int i=0;i<rb.Length;i+=4)f.Write(rb.Slice(i,3));}
 if(args.Length>3 && args[3]!="-"){g.Draw(pic);var raw=MemoryMarshal.AsBytes(pic.Pixels.AsSpan());using var f=File.Create(args[3]);f.Write(System.Text.Encoding.ASCII.GetBytes($"P6\n{pic.Width} {pic.Height}\n255\n"));for(int i=0;i<raw.Length;i+=4) f.Write(raw.Slice(i,3));}
Console.WriteLine($"DONE frames={frames} firstPlay={firstPlay} elapsedMs={sw.ElapsedMilliseconds}");
 }
 static void Synthetic(){
 byte[] p=Enumerable.Repeat((byte)0xEA,8*16384).ToArray(),c=new byte[32768];
 void Put(int bank,int addr,params byte[] bytes)=>bytes.CopyTo(p,bank*16384+(addr&0x3fff));
 // Entirely original short functional fixtures: a reset subroutine, NMI,
 // a stack round trip, a bank switch, a save hook and a preview-only draw.
 Put(5,0xa6a0,0xA9,0x80,0x8D,0,0x20,0xA2,3,0xE6,0x22,0xCA,0xD0,0xFB,0x20,0,0xA7,0x60);
 Put(5,0xa700,0xA9,0x3C,0x48,0xA9,0,0x68,0x85,0x23,0x60);
 Put(7,0xFFFA,0x00,0xC1);Put(7,0xC100,0xE6,0x40,0x2C,2,0x20,0x50,0xFB,0x40);
 Put(5,0xB9CA,0xA9,0xA7,0x8D,0x00,0x74,0x60);
 Put(7,0xD5A7,0xA9,0x69,0x8D,0x20,0x02,0xA9,0xB7,0x85,0x11,0x60);
 var z=new Zelda2Code(p,c,0);Must(!z.UsesStage3BBanks,"synthetic code must run through CPU");Must(z.R[0x22]==3&&z.R[0x23]==0x3C,"reset/JSR/flags/shared stack");
 for(int i=0;i<120;i++)z.Frame();Must(z.R[0x40]==120,"NMI/RTI and status");
 var hold=new Zelda2Code.Held(null);z.State(hold);z.Frame();z.State(new Zelda2Code.Held(hold.Made));Must(z.R[0x40]==120,"state roundtrip");
 z.SaveGame();Must(z.Kept[0x1400]==0xA7&&z.KeptChanged,"SRAM save");
 var before=(byte[])z.R.Clone();var sprites=new byte[256];Must(z.Beside(32,sprites)&&sprites[0x20]==0x69&&before.SequenceEqual(z.R),"offscreen execution rollback");
 // Mapper write sequence changes switchable PRG view while executing fixed bank.
 var v=new List<byte>();foreach(byte bit in new byte[]{1,1,0,0,0})v.AddRange(new byte[]{0xA9,bit,0x8D,0,0xE0});
 v.AddRange(new byte[]{0xAD,0,0x90,0x85,0x55,0x40});Put(7,0xC100,v.ToArray());Put(3,0x9000,0x6B);z.Frame();Must(z.Bank==3&&z.R[0x55]==0x6B,"mapper view");
 Put(7,0xC100,0x02);bool rejected=false;try{z.Frame();}catch(InvalidOperationException){rejected=true;}Must(rejected,"invalid guest opcode");
 Console.WriteLine("PASS 7 synthetic groups: reset+JSR/shared stack, NMI+status, state, SRAM, offscreen rollback, mapper, invalid opcode.");
 }
}
