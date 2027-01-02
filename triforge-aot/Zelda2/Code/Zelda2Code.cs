namespace Triforge.Zelda2;

/// <summary>
/// Selects the Stage 3B bank translation only for matching code. Other revisions use the cartridge CPU. The system exposes its memory,
/// its three registers, and the ways out to the picture (<see cref="Screen"/>), the sound (<see cref="Zelda2Sound"/>) and the buttons.
/// </summary>
public sealed partial class Zelda2Code
{
    /// <summary>The game's memory, $0000 to $07FF: where Link is, what he has, every enemy.</summary>
    public readonly byte[] R = new byte[0x800];
    /// <summary>What the cartridge keeps, $6000 to $7FFF: the three game files, and the place being played.</summary>
    public readonly byte[] Kept = new byte[0x2000];

    private readonly byte[] _prg;
    private readonly RuntimeCpu _cpu;
    // The old frame-state layout is intentionally retained: T, _c and _to have
    // shared by the bank translation and the cartridge CPU.
    public bool UsesStage3BBanks { get; }
    private byte A, X, Y, S, T;
    private bool C, V, _c;
    private byte _n, _z;        // what the last result was: below zero (bit 7 of _n), zero (_z)
    private int _to;            // where the last routine that ended goes on

    public Screen Screen { get; }
    public Zelda2Sound Sound { get; }

    /// <summary>The player's buttons, as the console's controller gives them: A, B, Select, Start, Up, Down, Left, Right from bit 7 down.</summary>
    public byte Pad { get; set; }
    private int _padAt;

    /// <summary>The bank of the program at $8000.</summary>
    public int Bank { get; private set; }

    public Zelda2Code(byte[] prg, byte[] chr, int soundRate)
    {
        if (prg is null || prg.Length < 8 * 0x4000) throw new ArgumentException("Expected 8 complete program banks.", nameof(prg));
        if (chr is null || chr.Length < 0x2000) throw new ArgumentException("Expected cartridge graphics.", nameof(chr));
        _prg = prg;
        // Exact RU 1.1 program tested against the interpreter over 2,280 frames.
        // Match PRG, never a filename or a language tag. Other modified code stays on the CPU.
        UsesStage3BBanks = Triforge.RomData.NesTables.HasOriginalZelda2Program(prg) ||
            Convert.ToHexString(Triforge.CartridgeDigest.Sha256(prg)) ==
                "9AE229BC6189131BF1744EC27124C847DA615C9C37D544513B9ACC6D1700691A";
        _cpu = new RuntimeCpu(this);
        Screen = new Screen(chr);
        Sound = new Zelda2Sound(prg, soundRate);
        Start();
    }

    // ---- The frame

    /// <summary>The console is switched on.</summary>
    public void Start()
    {
        Array.Clear(R);
        Screen.Reset();
        (A, X, Y, S, C, V, _n, _z) = (0, 0, 0, 0xFF, false, false, 0, 1);
        Bank = 5;
        if (UsesStage3BBanks) Outside(ResetMemory);
        else Call(0xA6A0);
    }

    /// <summary>One frame, a sixtieth of a second: what the game does each time the screen has been drawn, then the loading of a place when one is asked for.</summary>
    public void Frame()
    {
        Screen.BeginFrame();
        if (Screen.CallsFrames)
        {
            byte before = S;
            Push(0xFF); Push(0xFF); Push((byte)(Flags & 0xEF));
            if (UsesStage3BBanks) TheFrame();
            else Run(Read(0xFFFA) | Read(0xFFFB) << 8, isNmi: true);
            if (S != before)
                throw new InvalidOperationException($"Zelda II: the frame did not end where it began (mode {R[0x736]}, bank {Bank}).");
        }
        // (the console does this between two frames, over several: with the screen black, and only the music going on)
        if (R[0x736] is 0x08 or 0x14 && R[0x76C] == 1)
        {
            R[0x100] = 0x40;
            if (UsesStage3BBanks) Outside(LoadPlace);
            else Call(0xC4CB);
            R[0x100] = 0xC0;
        }
        Sound.EndFrame();
    }

    // Entry points name only locations in a supported user-provided cartridge.
    // A subroutine returns to the host via RTS (or RTI for the frame NMI).
    private void Outside(Action routine)
    {
        From(0xFFFE);
        routine();
        if (_to != 0xFFFE)
            throw new InvalidOperationException($"Zelda II: a routine ended at {_to:X4} (mode {R[0x736]}, bank {Bank}).");
    }
    private void Call(int address)
    {
        From(0xFFFE);
        Run(address);
    }

    private void Run(int address, bool isNmi = false)
    {
        _cpu.Run(address, isNmi);
        _to = 0xFFFE;
    }

    /// <summary>Where the three game files are in <see cref="Kept"/> (from $6000), with their copies.</summary>
    public const int Files = 0x7400, FilesSize = 0x400;
    /// <summary>The game wrote in its files since this was last put back to false.</summary>
    public bool KeptChanged { get; set; }

    /// <summary>The game's own saving of the file being played, asked for between two frames.</summary>
    public void SaveGame()
    {
        var before = R[..0x10];
        (byte a, byte x, byte y, int bank) = (A, X, Y, Bank);
        Bank = 5;
        if (UsesStage3BBanks) Outside(SaveFile);
        else Call(0xB9CA);
        before.CopyTo(R, 0);
        (A, X, Y, Bank) = (a, x, y, bank);
    }

    // ---- Its states

    /// <summary>A state being written, or read back: the same steps for both.</summary>
    internal sealed class Held(byte[]? from)
    {
        private readonly MemoryStream _to = new();
        private int _at;

        public byte[] Made => _to.ToArray();
        public void Bytes(Span<byte> v) { if (from == null) _to.Write(v); else { from.AsSpan(_at, v.Length).CopyTo(v); _at += v.Length; } }
        public void Byte(ref byte v) => Bytes(new Span<byte>(ref v));
        public void Flag(ref bool v) { byte b = (byte)(v ? 1 : 0); Byte(ref b); v = b != 0; }
        public void Number(ref int v)
        {
            Span<byte> b = stackalloc byte[4];
            System.Buffers.Binary.BinaryPrimitives.WriteInt32LittleEndian(b, v);
            Bytes(b);
            v = System.Buffers.Binary.BinaryPrimitives.ReadInt32LittleEndian(b);
        }
    }

    /// <summary>All of the game but its three files, which stay as they are.</summary>
    internal void State(Held held)
    {
        held.Bytes(R);
        held.Bytes(Kept.AsSpan(0, Files - 0x6000));
        held.Bytes(Kept.AsSpan(Files - 0x6000 + FilesSize));
        held.Byte(ref A); held.Byte(ref X); held.Byte(ref Y); held.Byte(ref S); held.Byte(ref T); held.Byte(ref _n); held.Byte(ref _z);
        held.Flag(ref C); held.Flag(ref V); held.Flag(ref _c);
        int bank = Bank;
        held.Number(ref bank); held.Number(ref _to); held.Number(ref _padAt); held.Number(ref _told); held.Number(ref _bits);
        Bank = bank;
        Screen.State(held);
    }

    // ---- What is past the sides

    private readonly byte[] _keptR = new byte[0x800], _keptKept = new byte[0x2000];

    /// <summary>
    /// The sprites of the enemies and the things that are in the place but past the screen's sides: the game's own routine for them, once more, as if the view
    /// were <paramref name="by"/> points farther along; then all is put back as it was. The game goes on with nothing of it.
    /// </summary>
    /// <returns>false: it could not be asked now</returns>
    internal bool Beside(int by, Span<byte> sprites)
    {
        R.CopyTo(_keptR, 0);
        Kept.CopyTo(_keptKept, 0);
        var (a, x, y, s, t, c, v, _c1, n, z, to, bank, told, bits, changed) = (A, X, Y, S, T, C, V, _c, _n, _z, _to, Bank, _told, _bits, KeptChanged);
        bool done = true;
        try
        {
            int at = (R[0x72A] << 8 | R[0x72C]) + by;
            (R[0x72A], R[0x72C]) = ((byte)(at >> 8), (byte)at);
            R.AsSpan(0x200, 0x100).Fill(0xF8);
            Bank = R[0x769] & 7;
            _beside = true;
            From(0xFFFE);
            if (UsesStage3BBanks) At_7D5A7();
            else Run(0xD5A7);
            R.AsSpan(0x200, 0x100).CopyTo(sprites);
        }
        catch (Exception e) when (e is InvalidOperationException or IndexOutOfRangeException) { done = false; }
        _beside = false;
        _keptR.CopyTo(R, 0);
        _keptKept.CopyTo(Kept, 0);
        (A, X, Y, S, T, C, V, _c, _n, _z, _to, Bank, _told, _bits, KeptChanged) = (a, x, y, s, t, c, v, _c1, n, z, to, bank, told, bits, changed);
        return done;
    }

    private bool _beside;

    // ---- Calls

    // A call keeps where it comes from in the game's own memory, as the console does: some routines take it away, to end the one that called them too.
    private void From(int back) { Push((byte)(back >> 8)); Push((byte)back); }
    private void Back() { int low = Pull(); _to = low | Pull() << 8; }
    private void BackFromFrame() { Flags = Pull(); Back(); }

    private void Push(byte v) => R[0x100 + S--] = v;
    private byte Pull() => R[0x100 + ++S];

    /// <summary>The routine at an address the game worked out, in the bank that is in.</summary>
    private void Go(int at)
    {
        bool gone = at >= 0xC000 ? GoIn7(at) : Bank switch { 0 => GoIn0(at), 1 => GoIn1(at), 2 => GoIn2(at), 3 => GoIn3(at), 4 => GoIn4(at), 5 => GoIn5(at), 6 => GoIn6(at), _ => GoIn7(at) };
        if (!gone)
            Lost(at);
    }

    private void Lost(int at) => throw new InvalidOperationException($"Zelda II: no routine at {at:X4} of bank {Bank} (mode {R[0x736]}, routine {R[0x73D]}).");

    private byte Flags
    {
        get => (byte)(_n & 0x80 | (V ? 0x40 : 0) | (UsesStage3BBanks ? 0x30 : 0x20) | (_z == 0 ? 2 : 0) | (C ? 1 : 0));
        set { _n = value; V = (value & 0x40) != 0; _z = (byte)(~value & 2); C = (value & 1) != 0; }
    }

    // ---- Sums

    private void Add(byte v)
    {
        int sum = A + v + (C ? 1 : 0);
        V = ((A ^ sum) & (v ^ sum) & 0x80) != 0;
        C = sum > 0xFF;
        A = (byte)sum;
    }

    private void AddOnly(byte v) => A = (byte)(A + v + (C ? 1 : 0));
    private void Sub(byte v) => Add((byte)~v);
    private void SubOnly(byte v) => A = (byte)(A - v - (C ? 0 : 1));

    // ---- Memory

    private int Word(int at) => at < 0xFF ? R[at] | R[at + 1] << 8 : Read(at) | Read(at == 0xFF ? 0 : at + 1) << 8;

    private sealed class RuntimeCpu(Zelda2Code host) : Triforge.Classic.Processor
    {
        private bool _statusBit;
        protected override byte[] StackPageMemory => host.R;
        protected override int Read(int address) =>
            _statusBit && (address & 0xFFFF) == 0x2002 && !host._beside
                ? host.Screen.AfterCounters() : host.Read(address);
        protected override void Write(int address, int value) => host.Write(address, (byte)value);

        // Official NMOS 6502 opcodes, excluding BRK: guest BRK is an error at
        // this subroutine-level boundary, never a successful host return.
        private static bool Supported(int op)
        {
            if ((op & 3) == 1) return op != 0x89;
            return op is 0x06 or 0x08 or 0x0A or 0x0E or 0x10 or 0x16 or 0x18 or 0x1E
                or 0x20 or 0x24 or 0x26 or 0x28 or 0x2A or 0x2C or 0x2E or 0x30 or 0x36 or 0x38 or 0x3E
                or 0x40 or 0x46 or 0x48 or 0x4A or 0x4C or 0x4E or 0x50 or 0x56 or 0x58 or 0x5E
                or 0x60 or 0x66 or 0x68 or 0x6A or 0x6C or 0x6E or 0x70 or 0x76 or 0x78 or 0x7E
                or 0x84 or 0x86 or 0x88 or 0x8A or 0x8C or 0x8E or 0x90 or 0x94 or 0x96 or 0x98 or 0x9A
                or 0xA0 or 0xA2 or 0xA4 or 0xA6 or 0xA8 or 0xAA or 0xAC or 0xAE or 0xB0 or 0xB4 or 0xB6
                or 0xB8 or 0xBA or 0xBC or 0xBE or 0xC0 or 0xC4 or 0xC6 or 0xC8 or 0xCA or 0xCC or 0xCE
                or 0xD0 or 0xD6 or 0xD8 or 0xDE or 0xE0 or 0xE4 or 0xE6 or 0xE8 or 0xEA or 0xEC or 0xEE
                or 0xF0 or 0xF6 or 0xF8 or 0xFE;
        }

        public void Run(int address, bool isNmi)
        {
            (_a, _x, _y, _s, _pc) = (host.A, host.X, host.Y, host.S, address);
            (_c, _v, _n, _z) = (host.C, host.V, (host._n & 128) != 0, host._z == 0);
            _i = (host.T & 4) != 0; _d = (host.T & 8) != 0;
            const int budget = 1_000_000;
            int steps = 0, lastOpcode = -1;
            for (; _pc != 0xFFFF; steps++)
            {
                if (_pc < 0x8000 || _pc > 0xFFFF || steps >= budget)
                    throw new InvalidOperationException($"Zelda II cartridge routine did not return (bank {host.Bank}, PC {_pc:X4}).");
                int op = lastOpcode = host.Read(_pc);
                if (!Supported(op))
                    throw new InvalidOperationException($"Unsupported opcode {op:X2} at bank {host.Bank}, PC {_pc:X4}.");
                // The native renderer's split occurs when BIT polls PPUSTATUS
                // for sprite-zero hit; ordinary loads still read normal status.
                _statusBit = op == 0x2C;
                Step();
            }
            if (steps == 0 || lastOpcode != (isNmi ? 0x40 : 0x60) || ((_s - host.S) & 255) != (isNmi ? 3 : 2))
                throw new InvalidOperationException("Zelda II cartridge routine did not return through its expected call frame.");
            (host.A, host.X, host.Y, host.S) = ((byte)_a, (byte)_x, (byte)_y, (byte)_s);
            (host.C, host.V, host._n, host._z) = (_c, _v, (byte)(_n ? 128 : 0), (byte)(_z ? 0 : 1));
            host.T = (byte)((_i ? 4 : 0) | (_d ? 8 : 0));
        }
    }

    /// <summary>A byte of the game's memory, of what is kept, or of the cartridge.</summary>
    public byte Read(int at)
    {
        at &= 0xFFFF;
        if (at >= 0xC000) return _prg[0x1C000 + (at & 0x3FFF)];
        if (at >= 0x8000) return _prg[Bank << 14 | at & 0x3FFF];
        if (at >= 0x6000) return Kept[at & 0x1FFF];
        if (at < 0x2000) return R[at & 0x7FF];
        if (at < 0x4000) return _beside ? (byte)0 : Screen.Read(at & 7);
        if (at != 0x4016) return 0;
        return (byte)(0x40 | (_padAt < 8 ? Pad >> 7 - _padAt++ & 1 : 1));
    }

    private void Write(int at, byte v)
    {
        at &= 0xFFFF;
        if (at >= 0x8000) Mapper(at, v);
        else if (at >= 0x6000)
        {
            KeptChanged |= at is >= Files and < Files + FilesSize && Kept[at & 0x1FFF] != v;
            Kept[at & 0x1FFF] = v;
        }
        else if (at < 0x2000) R[at & 0x7FF] = v;
        else if (_beside) { }
        else if (at < 0x4000) Screen.Write(at & 7, v);
        else if (at == 0x4014) Screen.TakeSprites(R.AsSpan(v << 8 & 0x7FF, 0x100));
        else if (at == 0x4016) _padAt = 0;
        else if (at < 0x4018) Sound.Ask(at & 31, v);
    }

    // The cartridge is told what to put in, a bit at a time: five writes make one number.
    private int _told, _bits;

    private void Mapper(int at, byte v)
    {
        if ((v & 0x80) != 0) { (_told, _bits) = (0, 0); return; }
        _told |= (v & 1) << _bits;
        if (++_bits < 5) return;
        switch (at >> 13 & 3)
        {
            case 0 or 1 or 2 when _beside: break;
            case 0: Screen.Mirroring = _told & 3; Screen.Halves = (_told & 16) != 0; break;
            case 1: Screen.LowPictures = _told; break;
            case 2: Screen.HighPictures = _told; break;
            default: Bank = _told & 7; break;
        }
        (_told, _bits) = (0, 0);
    }
}
