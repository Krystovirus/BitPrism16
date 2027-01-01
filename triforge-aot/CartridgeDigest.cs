using System;
using System.Buffers.Binary;
using System.Numerics;

namespace Triforge;

// Portable identity/cache digests per FIPS 180-4, sections 5.1.1 and 6.1/6.2:
// https://csrc.nist.gov/pubs/fips/180-4/upd1/final.
// No external crypto library required. SHA-1 retained only for compatibility with
// existing ROM fingerprints; these APIs are not for signatures or authentication.
internal static class CartridgeDigest
{
    internal static byte[] Sha1(ReadOnlySpan<byte> data, ReadOnlySpan<byte> tail = default) => Digest(data, tail, true);
    internal static byte[] Sha256(ReadOnlySpan<byte> data) => Digest(data, default, false);

    internal static byte[] Sha256(System.IO.Stream data)
    {
        ArgumentNullException.ThrowIfNull(data);
        Span<uint> state = stackalloc uint[8] {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
            0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
        // ReadAtLeast assembles a complete block despite short reads.
        Span<byte> block=stackalloc byte[64]; ulong bytes=0;
        int n;
        while((n=data.ReadAtLeast(block,block.Length,false))==64)
        {bytes+=64; Compress256(state,block);}
        bytes+=(ulong)n;
        block[n++]=0x80; block[n..].Clear();
        if(n>56){Compress256(state,block);block.Clear();}
        BinaryPrimitives.WriteUInt64BigEndian(block[56..],bytes*8);
        Compress256(state,block);
        byte[] result=new byte[32];
        for(int i=0;i<8;i++) BinaryPrimitives.WriteUInt32BigEndian(result.AsSpan(i*4),state[i]);
        return result;
    }

    private static byte[] Digest(ReadOnlySpan<byte> first, ReadOnlySpan<byte> second, bool sha1)
    {
        Span<uint> state = stackalloc uint[8];
        if (sha1) { state[0]=0x67452301; state[1]=0xefcdab89; state[2]=0x98badcfe; state[3]=0x10325476; state[4]=0xc3d2e1f0; }
        else { state[0]=0x6a09e667; state[1]=0xbb67ae85; state[2]=0x3c6ef372; state[3]=0xa54ff53a;
            state[4]=0x510e527f; state[5]=0x9b05688c; state[6]=0x1f83d9ab; state[7]=0x5be0cd19; }
        ulong bits = ((ulong)first.Length + (ulong)second.Length) * 8;
        while (first.Length >= 64) { Compress(state, first[..64], sha1); first=first[64..]; }

        Span<byte> block = stackalloc byte[64]; block.Clear();
        int used=first.Length;
        first.CopyTo(block);
        if(used!=0)
        {
            int join=Math.Min(64-used,second.Length);
            second[..join].CopyTo(block[used..]); second=second[join..]; used+=join;
            if(used==64) { Compress(state,block,sha1); used=0; }
        }
        if(used==0)
        {
            while(second.Length>=64) { Compress(state,second[..64],sha1); second=second[64..]; }
            second.CopyTo(block); used=second.Length;
        }
        block[used++]=0x80;
        block[used..].Clear();
        if(used>56) { Compress(state,block,sha1); block.Clear(); }
        BinaryPrimitives.WriteUInt64BigEndian(block[56..],bits);
        Compress(state,block,sha1);
        byte[] result=new byte[sha1?20:32];
        for(int i=0;i<result.Length/4;i++) BinaryPrimitives.WriteUInt32BigEndian(result.AsSpan(i*4),state[i]);
        return result;
    }

    private static void Compress(Span<uint> state, ReadOnlySpan<byte> block, bool sha1)
    {
        if(sha1) Compress1(state,block); else Compress256(state,block);
    }

    private static void Compress1(Span<uint> s, ReadOnlySpan<byte> block)
    {
        unchecked {
            Span<uint> w=stackalloc uint[80];
            for(int i=0;i<16;i++) w[i]=BinaryPrimitives.ReadUInt32BigEndian(block[(i*4)..]);
            for(int i=16;i<80;i++) w[i]=BitOperations.RotateLeft(w[i-3]^w[i-8]^w[i-14]^w[i-16],1);
            uint a=s[0], b=s[1], c=s[2], d=s[3], e=s[4];
            for(int i=0;i<80;i++)
            {
                uint f,k;
                if(i<20) { f=(b&c)|(~b&d); k=0x5a827999; }
                else if(i<40){f=b^c^d;k=0x6ed9eba1;}
                else if(i<60){f=(b&c)|(b&d)|(c&d);k=0x8f1bbcdc;}
                else {f=b^c^d;k=0xca62c1d6;}
                uint t=BitOperations.RotateLeft(a,5)+f+e+k+w[i];
                (a,b,c,d,e)=(t,a,BitOperations.RotateLeft(b,30),c,d);
            }
            s[0]+=a; s[1]+=b; s[2]+=c; s[3]+=d; s[4]+=e;
        }
    }

    private static ReadOnlySpan<uint> K =>
    [
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2,
    ];

    private static uint R(uint x,int n)=>BitOperations.RotateRight(x,n);

    private static void Compress256(Span<uint> s, ReadOnlySpan<byte> block)
    {
        unchecked {
            Span<uint> w=stackalloc uint[64]; var k=K;
            for(int i=0;i<16;i++) w[i]=BinaryPrimitives.ReadUInt32BigEndian(block[(i*4)..]);
            for(int i=16;i<64;i++)
            {
                uint x=w[i-15], y=w[i-2];
                w[i]=w[i-16]+(R(x,7)^R(x,18)^(x>>3))+w[i-7]+(R(y,17)^R(y,19)^(y>>10));
            }
            uint a=s[0],b=s[1],c=s[2],d=s[3],e=s[4],f=s[5],g=s[6],h=s[7];
            for(int i=0;i<64;i++)
            {
                uint t1=h+(R(e,6)^R(e,11)^R(e,25))+((e&f)^(~e&g))+k[i]+w[i];
                uint t2=(R(a,2)^R(a,13)^R(a,22))+((a&b)^(a&c)^(b&c));
                (a,b,c,d,e,f,g,h)=(t1+t2,a,b,c,d+t1,e,f,g);
            }
            s[0]+=a;s[1]+=b;s[2]+=c;s[3]+=d;s[4]+=e;s[5]+=f;s[6]+=g;s[7]+=h;
        }
    }
}
