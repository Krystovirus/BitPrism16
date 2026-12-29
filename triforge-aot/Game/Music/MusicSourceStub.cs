using System;

namespace Triforge.Music;

// Minimal headless stub for optional mod MusicPack streaming (standard SPC700/MSU-PCM audio runs natively).
public sealed class MusicSource : IDisposable
{
    public int Channels => 2;
    public int SampleRate => 44100;
    public long LoopStart => -1;
    public bool LoopsItself => false;
    public long Position => 0;
    public static readonly string[] Extensions = { ".pcm", ".wav" };

    public static MusicSource Open(string path) =>
        throw new NotSupportedException("MusicPack streaming disabled in headless BitPrism AOT core");
    public int Read(float[] dst, int frames) => 0;
    public void Seek(long frame) { }
    public void Dispose() { }
}
