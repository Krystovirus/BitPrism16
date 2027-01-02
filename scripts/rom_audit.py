from pathlib import Path
import zlib,zipfile,re,json,collections,sys
sys.stdout.reconfigure(encoding='utf-8')
base=Path(sys.argv[1])
exts='nes fds unf unif sfc smc gb gbc gba md gen smd bin sms gg'.split()
def it():
 for sysid in 'nes fds snes gb gbc gba megadrive mastersystem gamegear'.split():
  for p in sorted((base/sysid).rglob('*')):
   ext=p.suffix[1:].lower()
   if not p.is_file():continue
   if ext in exts and p.stat().st_size<=64*1024**2:yield sysid,p.name,'',p.read_bytes(),p
   if ext=='zip':
    with zipfile.ZipFile(p) as z:
     names=[i for i in z.namelist() if i.split('.')[-1].lower() in exts]
     if not names:print("No cart",p.name)
     for f in names:
      if z.getinfo(f).file_size<=64*1024**2:yield sysid,p.name,Path(f).name,z.read(f),p

import hashlib
def projects():
 rules=json.loads(Path(__file__).with_name('rom_projects.json').read_text('utf8'))
 for group,name,entry,b,p in it():
  key=re.split(r'[\[(]',Path(entry or name).stem)[0].lower()
  key=re.sub('[^a-z0-9]','',key)
  crc='%08X'%zlib.crc32(b)
  out=[]
  for system,pat,kind,url,note,h in rules:
   if group!=system or not re.fullmatch(pat,key):continue
   if h.startswith("payload:"):
    digest='%08X'%zlib.crc32(b[16+(512 if b[6]&4 else 0):]) if b.startswith(b'NES\x1a') else ''
    h=h[8:]
    mode='CRC32 PRG+CHR'
   elif h:
    size=len(h.split(',')[0])
    mode={8:'CRC32',32:'MD5',40:'SHA-1',64:'SHA-256'}[size]
    digest=crc if size==8 else hashlib.new({32:'md5',40:'sha1',64:'sha256'}[size],b).hexdigest()
   match='' if not h else ('✓ ' if digest.lower() in h.lower().split(',') else '≠ ')+mode
   out.append([kind,url,note,match])
  code=b[172:176].decode('ascii','replace') if group=='gba' else ''
  yield [group,name,entry,crc,len(b),out,code]
if __name__=='__main__':
 rows=list(projects())
 Path(sys.argv[2]).write_text(json.dumps(rows,ensure_ascii=False),encoding='utf8')
 print(len(rows),collections.Counter(x[0] for x in rows if x[5]))
 for x in rows:
  if x[-1] or any(t[-1].startswith('✓') for t in x[5]):print(x[1][:32],x[-1],[t[-1] for t in x[5]])
