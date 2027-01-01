"""Original 32K LoROM QA: boot SPC via CPU IPL protocol; confirm real DSP voice activity."""
from pathlib import Path
import struct
# All bytes below encode our own 65816/SPC test; no boot image or game data is embedded.
p=bytearray()
def emit(*b): p.extend(b)
def imm(n): emit(0xA9,n)
def sta(addr): emit(0x8D, addr&255,addr>>8)
def write(addr,n): imm(n); sta(addr)
def wait(addr,n): emit(0xAD,addr&255,addr>>8,0xC9,n,0xD0,0xF9)
def color(lo,hi): write(0x2121,0); write(0x2122,lo); write(0x2122,hi)
# Colors are stage markers, not illustrative frames.
emit(0x78,0xD8) # SEI CLD; reset state uses 8-bit A/X emulation mode.
write(0x2100,0x80); color(0x1f,0); write(0x2100,0x0f); write(0x1f00,0x10)
wait(0x2140,0xaa); wait(0x2141,0xbb); write(0x1f00,0x20)
# Voice 0 sample directory at RAM 0200 points to a silent, looped BRR block at 0204.
# DSP uses its own noise source (NON), not a song/sample from a game.
apu=bytearray([4,2,4,2]+[3]+[0]*8+[0]*3)
assert len(apu)==0x10
def mov(dp,n): apu.extend([0x8f,n,dp])
def dsp(reg,n): mov(0xf2,reg);mov(0xf3,n)
mov(0xf4,0x5a)
for r,v in [(0x6c,0x3f),(0x7d,0),(0x5d,2),(0x04,0),(0x05,0),(0x07,0x7f),(0x0c,0x40),(0x1c,0x40),(0x00,0x40),(0x01,0x40),(0x02,0),(0x03,0x10),(0x3d,1),(0x5c,0),(0x4c,1)]:dsp(r,v)
mov(0xf2,0x09); apu.extend([0xe4,0xf3,0xf0,0xfc]) # wait until OUTX != 0
mov(0xf5,0xa5);apu.extend([0x2f,0xfe]); assert len(apu)<251
write(0x2142,0);write(0x2143,2);write(0x2141,1);write(0x2140,0xcc);wait(0x2140,0xcc)
for i,n in enumerate(apu):
    write(0x2141,n);write(0x2140,i);wait(0x2140,i)
write(0x2142,0x10);write(0x2143,2);write(0x2141,0);write(0x2140,len(apu)+1)
wait(0x2140,0x5a);write(0x1f00,0x30);wait(0x2141,0xa5)
write(0x1f00,0xa5);color(0xe0,0x03);emit(0x80,0xfe)
rom=bytearray(0x8000);rom[:len(p)]=p;rom[0x7fc0:0x7fd5]=b'PRISM BOOT AUDIO QA  ';assert len(rom)==0x8000
rom[0x7fd5:0x7fdc]=bytes([0x20,0,5,0,1,0,0])
for vect in range(0x7fe4,0x8000,2):struct.pack_into('<H',rom,vect,0x8000)
# The checksum and complement together contribute exactly 510 to the byte sum.
s=(sum(rom)+510)&65535;struct.pack_into('<HH',rom,0x7fdc,s^65535,s)
assert sum(rom)&65535==s
Path(__file__).with_suffix('.sfc').write_bytes(rom)
print('Original CPU/SPC smoke LoROM: %d bytes; %d own uploaded SPC bytes.'%(len(rom),len(apu)))
