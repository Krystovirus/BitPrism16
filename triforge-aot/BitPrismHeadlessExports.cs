using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using Triforge.Classic;
using Triforge.RomData;
using Triforge.Snes;
using Triforge.Zelda1;
using Triforge.Zelda2;
using Triforge.ZeldaGame;

namespace Triforge.BitPrism;

[StructLayout(LayoutKind.Sequential)]
public struct TfPointLight
{
    public float X;
    public float Y;
    public float Radius;
    public float Intensity;
    public float R;
    public float G;
    public float B;
    public int CastShadows;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct TfFrameOut
{
    public uint CanvasWidth;
    public uint CanvasHeight;

    public uint* BgRgba;
    public byte* BgMaterial;
    public float BgScrollX;
    public float BgScrollY;

    public uint* SpritesRgba;
    public int HasSprites;

    public uint* ForegroundRgba;
    public int HasForeground;

    public uint* HudRgba;
    public int HasHud;

    public TfPointLight* Lights;
    public uint LightCount;

    public float AmbientR;
    public float AmbientG;
    public float AmbientB;
    public float AmbientIntensity;

    public short* AudioPcm;
    public uint AudioFrames;
    public uint AudioSampleRate;
}

internal enum ActiveGameKind
{
    None = 0,
    Alttp = 1,
    Zelda1 = 2,
    Zelda2 = 3
}

internal sealed unsafe class TriforgeSession : IDisposable
{
    private const int kMaxW = 512;
    private const int kMaxH = 240;
    private const int kAudioRate = 44100;
    private const int kAudioFramesPerTick = 735; // 44100 / 60

    private static readonly object s_globalLock = new();

    private string _saveDir = "";
    private string _saveFilePath = "";
    private bool _enableWidescreen = true;
    private bool _dualScreenActive = false;
    private ActiveGameKind _kind = ActiveGameKind.None;

    // ALttP state
    private byte[] _snesBgr0;
    private int _alttpWidth = 426;
    private int _alttpHeight = 240;
    private uint _frameCount;
    private uint _lastSramHash;

    // Classic NES (Zelda 1 / Zelda 2) state
    private IClassicGame _classic;
    private ClassicPicture _picture;
    private readonly byte[] _nesWramMirror = new byte[2048];
    private string _classicSaveDir = "";

    // Unmanaged output buffers (stable pointers for C++ wrapper; zero GC pin overhead per frame)
    private uint* _bgRgba;
    private byte* _bgMat;
    private uint* _sprRgba;
    private uint* _fgRgba;
    private uint* _hudRgba;
    private TfPointLight* _lights;
    private short* _pcmPtr;
    private readonly short[] _pcmManaged = new short[kAudioFramesPerTick * 2];

    public TriforgeSession()
    {
        nuint pxCount = (nuint)(kMaxW * kMaxH);
        _bgRgba  = (uint*)NativeMemory.AllocZeroed(pxCount, sizeof(uint));
        _bgMat   = (byte*)NativeMemory.AllocZeroed(pxCount, sizeof(byte));
        _sprRgba = (uint*)NativeMemory.AllocZeroed(pxCount, sizeof(uint));
        _fgRgba  = (uint*)NativeMemory.AllocZeroed(pxCount, sizeof(uint));
        _hudRgba = (uint*)NativeMemory.AllocZeroed(pxCount, sizeof(uint));
        _lights  = (TfPointLight*)NativeMemory.AllocZeroed(16, (nuint)sizeof(TfPointLight));
        _pcmPtr  = (short*)NativeMemory.AllocZeroed((nuint)(kAudioFramesPerTick * 2), sizeof(short));
    }

    public bool Init(string saveDir, bool enableWidescreen, bool dualScreenActive)
    {
        _saveDir = saveDir ?? "";
        _enableWidescreen = enableWidescreen;
        _dualScreenActive = dualScreenActive;
        if (!string.IsNullOrEmpty(_saveDir))
        {
            Directory.CreateDirectory(_saveDir);
        }
        return true;
    }

    public bool LoadGame(byte[] romBytes, string romPath)
    {
        if (romBytes == null || romBytes.Length < 16384)
            return false;

        lock (s_globalLock)
        {
            ShutdownGameLocked();

            if (NesRom.Is(romBytes))
            {
                return LoadClassicNesLocked(romBytes);
            }
            return LoadAlttpLocked(romBytes);
        }
    }

    private bool LoadClassicNesLocked(byte[] romBytes)
    {
        var nesRom = new NesRom(romBytes);
        var ver = nesRom.Version;
        if (ver == null || (ver.Game != ZeldaGameId.Zelda1 && ver.Game != ZeldaGameId.Zelda2))
            return false;

        // GameActivity selects ordinary FCEUmm if native hooks cannot safely
        // run on this particular cartridge. Never execute relocated table data.
        if (ver.Game == ZeldaGameId.Zelda2 && !nesRom.CanRunZelda2Hooks)
            return false;

        // Ensure Ppu static env exists as ClassicEngine expects
        ZeldaRtl.Env ??= new ZeldaEnv { ppu = new Ppu() };
        ZeldaRtl.Env.ppu ??= new Ppu();
        ZeldaRtl.Env.ppu.Reset();

        string sub = ver.Game == ZeldaGameId.Zelda1 ? "zelda1" : "zelda2";
        _classicSaveDir = string.IsNullOrEmpty(_saveDir)
            ? Path.Combine(Path.GetTempPath(), "bitprism16_" + sub)
            : Path.Combine(_saveDir, sub);
        Directory.CreateDirectory(_classicSaveDir);

        _classic = ver.Game switch
        {
            ZeldaGameId.Zelda1 => new Zelda1Game(nesRom.Prg, ver.Language, _classicSaveDir, kAudioRate),
            ZeldaGameId.Zelda2 => new Zelda2Game(nesRom.Prg, nesRom.Chr, _classicSaveDir, kAudioRate, nesRom.ExecutablePrg),
            _ => null
        };
        if (_classic == null) return false;

        _classic.Modern = true;
        _classic.CountersAway = _dualScreenActive;
        _picture = new ClassicPicture
        {
            Modern = true,
            CapturePrismLayers = true
        };
        _picture.Shape(_enableWidescreen ? 64 : 0); // 384x240 widescreen or 256x240 4:3
        _kind = ver.Game == ZeldaGameId.Zelda1 ? ActiveGameKind.Zelda1 : ActiveGameKind.Zelda2;
        _saveFilePath = Path.Combine(_classicSaveDir, ver.Game == ZeldaGameId.Zelda1 ? "zelda1.json" : "zelda2.sav");
        _frameCount = 0;
        Array.Clear(_nesWramMirror);
        return true;
    }

    private bool LoadAlttpLocked(byte[] romBytes)
    {
        var rom = new Rom(romBytes);
        if (rom.Version == null || !rom.Version.Supported)
            return false;

        string cacheDir = string.IsNullOrEmpty(_saveDir)
            ? Path.Combine(Path.GetTempPath(), "bitprism16_cache")
            : Path.Combine(_saveDir, "cache");
        Directory.CreateDirectory(cacheDir);

        string tag = rom.Sha1.Length >= 8 ? rom.Sha1.Substring(0, 8) : "alttp";
        int datVer = GameDataBuilder.VersionOf(rom.Version.Language ?? "us");
        string datPath = Path.Combine(cacheDir, $"zelda3_{tag}_v{datVer}.dat");
        string tblPath = Path.ChangeExtension(datPath, ".tables");

        if (!File.Exists(datPath))
        {
            byte[] dat = GameDataBuilder.Build(rom);
            string tmpDat = datPath + ".tmp";
            File.WriteAllBytes(tmpDat, dat);
            File.Move(tmpDat, datPath, true);

            byte[] tbl = GameDataBuilder.BuildTables(rom);
            if (tbl != null)
            {
                string tmpTbl = tblPath + ".tmp";
                File.WriteAllBytes(tmpTbl, tbl);
                File.Move(tmpTbl, tblPath, true);
            }
            else if (File.Exists(tblPath))
            {
                File.Delete(tblPath);
            }
        }

        // Configure headless ALttP runtime
        var cfg = Config.Instance;
        cfg.AudioFreq = kAudioRate;
        cfg.AudioChannels = 2;
        cfg.ExtendedAspectRatio = _enableWidescreen ? 85 : 0; // 426x240 16:9 widescreen
        cfg.ExtendY = true;
        cfg.EnhancedMode7 = true;
        cfg.EnableMsu = 0;
        cfg.Features0 = Features.kFeatures0_ExtendScreen64 |
                        Features.kFeatures0_WidescreenVisualFixes |
                        Features.kFeatures0_DimFlashes |
                        Features.kFeatures0_SkipIntroOnKeypress;

        Assets.LoadAssets(datPath);
        VersionTables.LoadBeside(datPath);
        Assets.LoadLinkGraphics(null);
        LoadGfx.InitializeStaticTilesetData();
        ZeldaRtl.Initialize();

        ZeldaRtl.g_wanted_zelda_features = cfg.Features0;
        ZeldaRtl.Env.ppu.SetOwnSides(cfg.ExtendedAspectRatio);
        ZeldaRtl.Env.ppu.SetExtraSideSpace(0, 0, 0);
        ZeldaRtl.Env.ppu.SetViewShift(0, 0);

        // Auto-select ROM language (supports USA, EU, JP, and RU Chief-Net automatically!)
        var langs = DataLanguages();
        string lang = langs.Count > 0 ? langs[0] : "us";
        if (lang != "us")
            ZeldaRtl.ZeldaSetLanguage(lang);
        DialogueAlphabets.Language = lang;

        _alttpWidth = 256 + 2 * cfg.ExtendedAspectRatio; // 426 when widescreen
        _alttpHeight = 240;
        _snesBgr0 = new byte[_alttpWidth * _alttpHeight * 4];

        // Unified .srm path shared with bsnes-hd for seamless "Prism-Upgrade" save migration!
        _saveFilePath = string.IsNullOrEmpty(_saveDir)
            ? ""
            : Path.Combine(_saveDir, "snes_zelda_alttp.srm");
        if (!string.IsNullOrEmpty(_saveFilePath) && File.Exists(_saveFilePath))
        {
            byte[] srm = File.ReadAllBytes(_saveFilePath);
            int copyN = Math.Min(srm.Length, Ram.sram.Length);
            Buffer.BlockCopy(srm, 0, Ram.sram, 0, copyN);
        }
        _lastSramHash = ComputeHash32(Ram.sram);

        _kind = ActiveGameKind.Alttp;
        _frameCount = 0;
        return true;
    }

    private static List<string> DataLanguages()
    {
        var list = new List<string>();
        for (int i = 0; i < 32; i++)
        {
            MemBlk mb = Assets.kDialogueMap(i);
            if (mb.ptr == null) break;
            MemBlk name = TypeHelpers.FindIndexInMemblk(mb, 0);
            if (name.ptr == null) break;
            list.Add(Encoding.UTF8.GetString(name.ptr, name.offset, name.size));
        }
        return list;
    }

    public bool RunFrame(uint bpButtons, short stickX, short stickY, TfFrameOut* outFrame)
    {
        if (outFrame == null) return false;
        lock (s_globalLock)
        {
            if (_kind == ActiveGameKind.Alttp)
            {
                return RunAlttpFrameLocked(bpButtons, stickX, stickY, outFrame);
            }
            if (_kind == ActiveGameKind.Zelda1 || _kind == ActiveGameKind.Zelda2)
            {
                return RunClassicFrameLocked(bpButtons, stickX, stickY, outFrame);
            }
            return false;
        }
    }

    private bool RunAlttpFrameLocked(uint bpButtons, short stickX, short stickY, TfFrameOut* outFrame)
    {
        int snesInput = MapBitPrismToSnesInputs(bpButtons, stickX, stickY);
        var ppu = ZeldaRtl.Env.ppu;
        ppu.hudApart = true;
        ppu.enhCapture = true;

        ZeldaRtl.RunFrame(snesInput);

        int renderFlags = Ppu.kPpuRenderFlags_NewRenderer |
                          Ppu.kPpuRenderFlags_Height240 |
                          Ppu.kPpuRenderFlags_NoSpriteLimits;
        // Keep 1x scale on Mode 7 so pixel buffer fits canvas cleanly without 4x overflow
        ZeldaRtl.DrawPpuFrame(_snesBgr0, _alttpWidth * 4, renderFlags);

        int w = _alttpWidth;
        int h = _alttpHeight;
        int roomW = ppu.roomWidth;
        int sideOffset = ppu.roomSide - ppu.extraLeftRight;

        uint[] enhInfo = ppu.enhInfo;
        uint[] enhObj = ppu.enhObj;
        uint[] hudPx = ppu.hudApartPixels;

        bool hasSprites = false;
        bool hasFg = false;
        bool hasHud = false;
        int lightCount = 0;

        int flameAccumX = 0, flameAccumY = 0, flameCount = 0;

        for (int y = 0; y < h; y++)
        {
            int dstRow = y * w;
            int srcRowBytes = y * w * 4;
            int enhRow = y * roomW + sideOffset;

            uint lastBgRgba = 0xFF0A0E18u;
            byte lastBgMat = 0;

            for (int x = 0; x < w; x++)
            {
                int di = dstRow + x;
                int si = srcRowBytes + x * 4;
                byte b = _snesBgr0[si + 0];
                byte g = _snesBgr0[si + 1];
                byte r = _snesBgr0[si + 2];
                uint rgba = (uint)r | ((uint)g << 8) | ((uint)b << 16) | 0xFF000000u;

                int ei = enhRow + x;
                uint info = (uint)ei < (uint)enhInfo.Length ? enhInfo[ei] : 0xfu;
                uint layer = info & 0xfu;
                uint prio = (info >> 8) & 0xfu;

                uint obj = (uint)ei < (uint)enhObj.Length ? enhObj[ei] : 0u;
                if (obj != 0u)
                {
                    _sprRgba[di] = obj;
                    hasSprites = true;
                }
                else
                {
                    _sprRgba[di] = 0u;
                }

                uint hud = (hudPx != null && (uint)ei < (uint)hudPx.Length) ? hudPx[ei] : 0u;
                if (hud != 0u)
                {
                    _hudRgba[di] = hud;
                    hasHud = true;
                }
                else
                {
                    _hudRgba[di] = 0u;
                }

                if (layer == 8u) // oamFire torch/flame sprite
                {
                    flameAccumX += x;
                    flameAccumY += y;
                    flameCount++;
                }

                // In Triforge Ppu.cs Mode 1: BG2 low = 0x7100 (prio 7), BG1 low = 0x8000 (prio 8),
                // BG2 high = 0xb100 (prio 11), BG1 high = 0xc000 (prio 12). Only prio >= 11 is CanopyHigh!
                bool isCanopy = (layer == 0u || layer == 1u) && prio >= 11u && ppu.mode != 7;
                bool isSpriteWinner = layer == 4u || layer == 6u || layer == 7u || layer == 8u;

                if (isCanopy)
                {
                    _fgRgba[di] = rgba;
                    hasFg = true;
                    _bgRgba[di] = lastBgRgba;
                    _bgMat[di] = lastBgMat;
                }
                else if (isSpriteWinner)
                {
                    _fgRgba[di] = 0u;
                    // Reconstruct continuous ground/water behind sprites for clean SSR reflections
                    _bgRgba[di] = lastBgRgba;
                    _bgMat[di] = lastBgMat;
                }
                else
                {
                    _fgRgba[di] = 0u;
                    _bgRgba[di] = rgba;
                    byte mat = ClassifyRgbMaterial(r, g, b);
                    _bgMat[di] = mat;
                    lastBgRgba = rgba;
                    lastBgMat = mat;
                }
            }
        }

        // Dynamic lights from ALttP WRAM (Link lantern + fire sprites)
        bool indoors = Ram.player_is_indoors != 0;
        byte gameMode = Ram.main_module_index;
        float ambR = indoors ? 0.62f : 0.94f;
        float ambG = indoors ? 0.68f : 0.95f;
        float ambB = indoors ? 0.82f : 0.92f;
        float ambI = indoors ? 0.72f : 0.96f;

        if (gameMode == 0x07 || gameMode == 0x09)
        {
            float sx = Math.Clamp((float)((Ram.link_x_coord - Ram.BG2HOFS_copy2) & 0x1FF) + ppu.extraLeftRight + 8f, 0f, w);
            float sy = Math.Clamp((float)((Ram.link_y_coord - Ram.BG2VOFS_copy2) & 0x1FF) + 8f, 0f, h);
            _lights[lightCount++] = new TfPointLight
            {
                X = sx,
                Y = sy,
                Radius = indoors ? 92f : 52f,
                Intensity = indoors ? 1.40f : 0.45f,
                R = 1.0f,
                G = indoors ? 0.76f : 0.94f,
                B = indoors ? 0.36f : 0.76f,
                CastShadows = indoors ? 1 : 0
            };
        }
        if (flameCount > 0 && lightCount < 16)
        {
            _lights[lightCount++] = new TfPointLight
            {
                X = (float)flameAccumX / flameCount,
                Y = (float)flameAccumY / flameCount,
                Radius = 78f,
                Intensity = 1.65f,
                R = 1.0f,
                G = 0.62f,
                B = 0.20f,
                CastShadows = 1
            };
        }

        // Render stereo SPC700 audio at 44100 Hz
        Audio.ZeldaRenderAudio(_pcmManaged, kAudioFramesPerTick, 2);
        Marshal.Copy(_pcmManaged, 0, (nint)_pcmPtr, kAudioFramesPerTick * 2);

        outFrame->CanvasWidth      = (uint)w;
        outFrame->CanvasHeight     = (uint)h;
        outFrame->BgRgba           = _bgRgba;
        outFrame->BgMaterial       = _bgMat;
        outFrame->BgScrollX        = Ram.BG2HOFS_copy2 & 0x3FF;
        outFrame->BgScrollY        = Ram.BG2VOFS_copy2 & 0x3FF;
        outFrame->SpritesRgba      = _sprRgba;
        outFrame->HasSprites       = hasSprites ? 1 : 0;
        outFrame->ForegroundRgba   = _fgRgba;
        outFrame->HasForeground    = hasFg ? 1 : 0;
        outFrame->HudRgba          = _hudRgba;
        outFrame->HasHud           = hasHud ? 1 : 0;
        outFrame->Lights           = _lights;
        outFrame->LightCount       = (uint)lightCount;
        outFrame->AmbientR         = ambR;
        outFrame->AmbientG         = ambG;
        outFrame->AmbientB         = ambB;
        outFrame->AmbientIntensity = ambI;
        outFrame->AudioPcm         = _pcmPtr;
        outFrame->AudioFrames      = kAudioFramesPerTick;
        outFrame->AudioSampleRate  = kAudioRate;

        _frameCount++;
        if ((_frameCount % 60u) == 0u)
        {
            FlushAlttpSramIfDirty();
        }
        return true;
    }

    private bool RunClassicFrameLocked(uint bpButtons, short stickX, short stickY, TfFrameOut* outFrame)
    {
        ClassicButtons cb = MapBitPrismToClassicButtons(bpButtons, stickX, stickY);
        _classic.Frame(cb);
        _picture.Modern = true;
        _picture.CapturePrismLayers = true;
        _classic.Draw(_picture);

        int w = _picture.Width;
        int h = _picture.Height;
        int pxCount = w * h;

        uint[] bgSrc = _picture.PrismBgRgba;
        uint[] sprSrc = _picture.PrismSprRgba;
        uint[] hudSrc = _picture.PrismHudRgba;
        ClassicLayer[] laySrc = _picture.PrismLayers;

        bool hasSprites = false;
        bool hasHud = false;

        for (int i = 0; i < pxCount; i++)
        {
            uint bg = bgSrc[i];
            _bgRgba[i] = bg;
            byte r = (byte)(bg & 0xFFu);
            byte g = (byte)((bg >> 8) & 0xFFu);
            byte b = (byte)((bg >> 16) & 0xFFu);

            ClassicLayer cl = laySrc[i];
            byte mat = cl == ClassicLayer.Fire ? (byte)7 : ClassifyRgbMaterial(r, g, b);
            _bgMat[i] = mat;

            uint sp = sprSrc[i];
            _sprRgba[i] = sp;
            if (sp != 0u) hasSprites = true;

            _fgRgba[i] = 0u;

            uint hd = hudSrc[i];
            _hudRgba[i] = hd;
            if (hd != 0u) hasHud = true;
        }

        // Convert ClassicScene dynamic lights into PointLight2D
        var scene = _classic.Scene;
        int lightCount = 0;
        int side = _picture.Side;
        if (scene != null)
        {
            for (int i = 0; i < scene.Lights.Count && lightCount < 16; i++)
            {
                var l = scene.Lights[i];
                _lights[lightCount++] = new TfPointLight
                {
                    X = l.X + side,
                    Y = l.Y,
                    Radius = Math.Max(36f, l.Reach * 1.4f),
                    Intensity = Math.Clamp(l.Strength * 1.35f, 0.35f, 2.2f),
                    R = 1.0f,
                    G = 0.72f,
                    B = 0.30f,
                    CastShadows = 1
                };
            }
        }

        // Populate live 2048-byte Companion WRAM mirror from IClassicGame.Panel
        UpdateClassicWramMirror();

        // Render 44100 Hz stereo NES APU audio
        _classic.Sound(_pcmManaged, kAudioFramesPerTick, 2);
        Marshal.Copy(_pcmManaged, 0, (nint)_pcmPtr, kAudioFramesPerTick * 2);

        float amb = scene != null ? Math.Clamp(scene.Ambient, 0.45f, 1.0f) : 0.94f;
        bool outdoors = scene == null || scene.Outdoors;

        outFrame->CanvasWidth      = (uint)w;
        outFrame->CanvasHeight     = (uint)h;
        outFrame->BgRgba           = _bgRgba;
        outFrame->BgMaterial       = _bgMat;
        outFrame->BgScrollX        = _picture.WorldX;
        outFrame->BgScrollY        = _picture.WorldY;
        outFrame->SpritesRgba      = _sprRgba;
        outFrame->HasSprites       = hasSprites ? 1 : 0;
        outFrame->ForegroundRgba   = _fgRgba;
        outFrame->HasForeground    = 0;
        outFrame->HudRgba          = _hudRgba;
        outFrame->HasHud           = hasHud ? 1 : 0;
        outFrame->Lights           = _lights;
        outFrame->LightCount       = (uint)lightCount;
        outFrame->AmbientR         = outdoors ? 0.95f : 0.70f;
        outFrame->AmbientG         = outdoors ? 0.96f : 0.74f;
        outFrame->AmbientB         = outdoors ? 0.92f : 0.86f;
        outFrame->AmbientIntensity = amb;
        outFrame->AudioPcm         = _pcmPtr;
        outFrame->AudioFrames      = kAudioFramesPerTick;
        outFrame->AudioSampleRate  = kAudioRate;

        _frameCount++;
        return true;
    }

    private void UpdateClassicWramMirror()
    {
        var p = _classic?.Panel;
        if (p == null) return;
        // Companion WRAM mirror layout (read by nes_zelda_1_companion.json & nes_zelda_2_companion.json):
        // 0x00: Hearts (quarter/half units -> scale to 8 units per heart to match ALttP HUD)
        // 0x01: MaxHearts (8 units per heart)
        // 0x02..0x03: Rupees / XP (u16 LE)
        // 0x04: Keys
        // 0x05: Bombs / MagicLevel
        // 0x06: Level / Palace
        // 0x07: Magic (0..128)
        // 0x08: Triforce / Crystals bitmask
        // 0x09: Attack level
        // 0x0A: Life level
        // 0x0C..0x0D: MapX (0..255)
        // 0x0E..0x0F: MapY (0..255)
        _nesWramMirror[0x00] = (byte)Math.Clamp(p.Hearts * 4, 0, 255);
        _nesWramMirror[0x01] = (byte)Math.Clamp(p.MostHearts * 4, 0, 255);
        ushort rup = (ushort)Math.Clamp(p.Rupees, 0, 65535);
        _nesWramMirror[0x02] = (byte)(rup & 0xFF);
        _nesWramMirror[0x03] = (byte)(rup >> 8);
        _nesWramMirror[0x04] = (byte)Math.Clamp(p.Keys, 0, 255);
        _nesWramMirror[0x05] = (byte)Math.Clamp(_kind == ActiveGameKind.Zelda1 ? p.Bombs : p.MagicLevel, 0, 255);
        _nesWramMirror[0x06] = (byte)Math.Clamp(p.Level, 0, 255);
        _nesWramMirror[0x07] = (byte)Math.Clamp(p.Magic, 0, 128);
        _nesWramMirror[0x08] = (byte)Math.Clamp(_kind == ActiveGameKind.Zelda1 ? p.Triforce : p.Crystals, 0, 255);
        _nesWramMirror[0x09] = (byte)Math.Clamp(p.Attack, 0, 255);
        _nesWramMirror[0x0A] = (byte)Math.Clamp(p.LifeLevel, 0, 255);
        ushort mx = (ushort)Math.Clamp((int)(p.MapX * 255f), 0, 255);
        ushort my = (ushort)Math.Clamp((int)(p.MapY * 255f), 0, 255);
        _nesWramMirror[0x0C] = (byte)(mx & 0xFF);
        _nesWramMirror[0x0D] = (byte)(mx >> 8);
        _nesWramMirror[0x0E] = (byte)(my & 0xFF);
        _nesWramMirror[0x0F] = (byte)(my >> 8);
    }

    public void Reset()
    {
        lock (s_globalLock)
        {
            if (_kind == ActiveGameKind.Alttp) ZeldaRtl.Reset(true);
            else _classic?.Reset();
        }
    }

    public void SetOption(string key, string value)
    {
        if (string.IsNullOrEmpty(key) || value == null) return;
        lock (s_globalLock)
        {
            if (key == "dual_screen_active")
            {
                _dualScreenActive = value == "1" || value == "true";
                if (_classic != null)
                    _classic.CountersAway = _dualScreenActive;
            }
            else if (key == "widescreen")
                _enableWidescreen = value == "1" || value == "true";
        }
    }

    public nuint GetMemorySize(uint domain)
    {
        lock (s_globalLock)
        {
            if (_kind == ActiveGameKind.Alttp)
            {
                return domain switch
                {
                    0 => (nuint)ZeldaRtl.g_ram.Length, // WRAM (131072 bytes)
                    1 => (nuint)Ram.sram.Length,       // SRAM (8192 bytes)
                    _ => 0
                };
            }
            if (_kind == ActiveGameKind.Zelda1 || _kind == ActiveGameKind.Zelda2)
            {
                return domain == 0 ? (nuint)_nesWramMirror.Length : 0;
            }
            return 0;
        }
    }

    public nuint ReadMemory(uint domain, uint address, byte* outBuf, nuint size)
    {
        if (outBuf == null || size == 0) return 0;
        lock (s_globalLock)
        {
            byte[] src = null;
            if (_kind == ActiveGameKind.Alttp)
            {
                if (domain == 0) src = ZeldaRtl.g_ram;
                else if (domain == 1) src = Ram.sram;
            }
            else if ((_kind == ActiveGameKind.Zelda1 || _kind == ActiveGameKind.Zelda2) && domain == 0)
            {
                src = _nesWramMirror;
            }
            if (src == null || address >= (uint)src.Length) return 0;
            int n = (int)Math.Min(size, (nuint)(src.Length - (int)address));
            Marshal.Copy(src, (int)address, (nint)outBuf, n);
            return (nuint)n;
        }
    }

    public nuint WriteMemory(uint domain, uint address, byte* inBuf, nuint size)
    {
        if (inBuf == null || size == 0) return 0;
        lock (s_globalLock)
        {
            byte[] dst = null;
            if (_kind == ActiveGameKind.Alttp)
            {
                if (domain == 0) dst = ZeldaRtl.g_ram;
                else if (domain == 1) dst = Ram.sram;
            }
            if (dst == null || address >= (uint)dst.Length) return 0;
            int n = (int)Math.Min(size, (nuint)(dst.Length - (int)address));
            Marshal.Copy((nint)inBuf, dst, (int)address, n);
            return (nuint)n;
        }
    }

    public nuint GetSaveSize()
    {
        lock (s_globalLock)
        {
            if (_kind == ActiveGameKind.Alttp) return (nuint)Ram.sram.Length;
            if (!string.IsNullOrEmpty(_saveFilePath) && File.Exists(_saveFilePath))
                return (nuint)new FileInfo(_saveFilePath).Length;
            return 0;
        }
    }

    public bool ExportSave(byte* outBuf, nuint maxSize)
    {
        if (outBuf == null) return false;
        lock (s_globalLock)
        {
            if (_kind == ActiveGameKind.Alttp)
            {
                if (maxSize < (nuint)Ram.sram.Length) return false;
                Marshal.Copy(Ram.sram, 0, (nint)outBuf, Ram.sram.Length);
                return true;
            }
            if (!string.IsNullOrEmpty(_saveFilePath) && File.Exists(_saveFilePath))
            {
                _classic?.Save();
                byte[] data = File.ReadAllBytes(_saveFilePath);
                if (maxSize < (nuint)data.Length) return false;
                Marshal.Copy(data, 0, (nint)outBuf, data.Length);
                return true;
            }
            return false;
        }
    }

    public bool ImportSave(byte* inBuf, nuint size)
    {
        if (inBuf == null || size == 0) return false;
        lock (s_globalLock)
        {
            if (_kind == ActiveGameKind.Alttp)
            {
                int copyN = (int)Math.Min(size, (nuint)Ram.sram.Length);
                Marshal.Copy((nint)inBuf, Ram.sram, 0, copyN);
                FlushAlttpSramForce();
                return true;
            }
            if (!string.IsNullOrEmpty(_saveFilePath))
            {
                byte[] data = new byte[(int)size];
                Marshal.Copy((nint)inBuf, data, 0, data.Length);
                File.WriteAllBytes(_saveFilePath, data);
                return true;
            }
            return false;
        }
    }

    public void Shutdown()
    {
        lock (s_globalLock)
        {
            ShutdownGameLocked();
        }
    }

    private void ShutdownGameLocked()
    {
        if (_kind == ActiveGameKind.Alttp)
        {
            FlushAlttpSramForce();
        }
        else if (_classic != null && _classic.CanSave)
        {
            try { _classic.Save(); } catch { }
        }
        _classic = null;
        _picture = null;
        _kind = ActiveGameKind.None;
    }

    private void FlushAlttpSramIfDirty()
    {
        uint h = ComputeHash32(Ram.sram);
        if (h != _lastSramHash)
        {
            _lastSramHash = h;
            FlushAlttpSramForce();
        }
    }

    private void FlushAlttpSramForce()
    {
        if (string.IsNullOrEmpty(_saveFilePath)) return;
        try { File.WriteAllBytes(_saveFilePath, Ram.sram); } catch { }
    }

    private static uint ComputeHash32(byte[] data)
    {
        uint h = 2166136261u;
        for (int i = 0; i < data.Length; i++)
            h = (h ^ data[i]) * 16777619u;
        return h;
    }

    private static byte ClassifyRgbMaterial(byte r, byte g, byte b)
    {
        if (b > r + 42 && b >= g && b >= 85) return 1; // WaterReflective
        if (r >= 185 && r > g + 55 && b < 50) return 2; // LavaEmissive
        if (g > r + 26 && g > b + 26 && g >= 72) return 4; // FoliageWind
        if (r + g + b <= 62) return 3; // SolidOccluder
        return 0; // Default
    }

    private static int MapBitPrismToSnesInputs(uint bp, short sx, short sy)
    {
        const short dz = 10000;
        int snes = 0;
        if ((bp & (1u << 5)) != 0) snes |= 1 << 0; // BTN_B -> B
        if ((bp & (1u << 7)) != 0) snes |= 1 << 1; // BTN_Y -> Y
        if ((bp & (1u << 11)) != 0) snes |= 1 << 2; // BTN_SELECT -> Select
        if ((bp & (1u << 10)) != 0) snes |= 1 << 3; // BTN_START -> Start
        if ((bp & (1u << 0)) != 0 || sy < -dz) snes |= 1 << 4; // BTN_UP
        if ((bp & (1u << 1)) != 0 || sy > dz)  snes |= 1 << 5; // BTN_DOWN
        if ((bp & (1u << 2)) != 0 || sx < -dz) snes |= 1 << 6; // BTN_LEFT
        if ((bp & (1u << 3)) != 0 || sx > dz)  snes |= 1 << 7; // BTN_RIGHT
        if ((bp & (1u << 4)) != 0) snes |= 1 << 8; // BTN_A -> A
        if ((bp & (1u << 6)) != 0) snes |= 1 << 9; // BTN_X -> X
        if ((bp & (1u << 8)) != 0) snes |= 1 << 10; // BTN_L -> L
        if ((bp & (1u << 9)) != 0) snes |= 1 << 11; // BTN_R -> R
        return snes;
    }

    private static ClassicButtons MapBitPrismToClassicButtons(uint bp, short sx, short sy)
    {
        const short dz = 10000;
        ClassicButtons cb = ClassicButtons.None;
        if ((bp & (1u << 0)) != 0 || sy < -dz) cb |= ClassicButtons.Up;
        if ((bp & (1u << 1)) != 0 || sy > dz)  cb |= ClassicButtons.Down;
        if ((bp & (1u << 2)) != 0 || sx < -dz) cb |= ClassicButtons.Left;
        if ((bp & (1u << 3)) != 0 || sx > dz)  cb |= ClassicButtons.Right;
        if ((bp & ((1u << 4) | (1u << 5))) != 0) cb |= ClassicButtons.A;
        if ((bp & ((1u << 6) | (1u << 7))) != 0) cb |= ClassicButtons.B;
        if ((bp & (1u << 10)) != 0) cb |= ClassicButtons.Start;
        if ((bp & (1u << 11)) != 0) cb |= ClassicButtons.Select;
        if ((bp & (1u << 8)) != 0)  cb |= ClassicButtons.ItemBefore;
        if ((bp & (1u << 9)) != 0)  cb |= ClassicButtons.ItemAfter;
        return cb;
    }

    public void Dispose()
    {
        Shutdown();
        if (_bgRgba != null)  { NativeMemory.Free(_bgRgba);  _bgRgba = null; }
        if (_bgMat != null)   { NativeMemory.Free(_bgMat);   _bgMat = null; }
        if (_sprRgba != null) { NativeMemory.Free(_sprRgba); _sprRgba = null; }
        if (_fgRgba != null)  { NativeMemory.Free(_fgRgba);  _fgRgba = null; }
        if (_hudRgba != null) { NativeMemory.Free(_hudRgba); _hudRgba = null; }
        if (_lights != null)  { NativeMemory.Free(_lights);  _lights = null; }
        if (_pcmPtr != null)  { NativeMemory.Free(_pcmPtr);  _pcmPtr = null; }
    }
}

public static unsafe class BitPrismHeadlessExports
{
    private static string ReadUtf8(byte* ptr) => ptr == null ? "" : (Marshal.PtrToStringUTF8((nint)ptr) ?? "");

    private static TriforgeSession Get(nint handle)
    {
        if (handle == 0) return null;
        return GCHandle.FromIntPtr(handle).Target as TriforgeSession;
    }

    // Optional additive capability; packagers can reject stale NativeAOT binaries.
    [UnmanagedCallersOnly(EntryPoint = "tf_has_z2_cartridge_executor")]
    public static uint HasZelda2CartridgeExecutor() => 1u;

    [UnmanagedCallersOnly(EntryPoint = "tf_get_abi_version")]
    public static uint GetAbiVersion() => 2u;

    [UnmanagedCallersOnly(EntryPoint = "tf_create")]
    public static nint Create()
    {
        var session = new TriforgeSession();
        return GCHandle.ToIntPtr(GCHandle.Alloc(session));
    }

    [UnmanagedCallersOnly(EntryPoint = "tf_destroy")]
    public static void Destroy(nint handle)
    {
        if (handle == 0) return;
        var gch = GCHandle.FromIntPtr(handle);
        if (gch.Target is TriforgeSession session)
        {
            session.Dispose();
        }
        gch.Free();
    }

    [UnmanagedCallersOnly(EntryPoint = "tf_init")]
    public static int Init(nint handle, byte* saveDirUtf8, int enableWidescreen, int dualScreenActive)
    {
        try
        {
            var s = Get(handle);
            return (s != null && s.Init(ReadUtf8(saveDirUtf8), enableWidescreen != 0, dualScreenActive != 0)) ? 1 : 0;
        }
        catch { return 0; }
    }

    [UnmanagedCallersOnly(EntryPoint = "tf_load_game")]
    public static int LoadGame(nint handle, byte* romData, int romSize, byte* romPathUtf8)
    {
        try
        {
            var s = Get(handle);
            if (s == null || romData == null || romSize <= 0) return 0;
            byte[] rom = new byte[romSize];
            Marshal.Copy((nint)romData, rom, 0, romSize);
            return s.LoadGame(rom, ReadUtf8(romPathUtf8)) ? 1 : 0;
        }
        catch { return 0; }
    }

    [UnmanagedCallersOnly(EntryPoint = "tf_run_frame")]
    public static int RunFrame(nint handle, uint buttons, short stickX, short stickY, TfFrameOut* outFrame)
    {
        try
        {
            var s = Get(handle);
            return (s != null && s.RunFrame(buttons, stickX, stickY, outFrame)) ? 1 : 0;
        }
        catch { return 0; }
    }

    [UnmanagedCallersOnly(EntryPoint = "tf_reset")]
    public static void Reset(nint handle)
    {
        try { Get(handle)?.Reset(); } catch { }
    }

    [UnmanagedCallersOnly(EntryPoint = "tf_shutdown")]
    public static void Shutdown(nint handle)
    {
        try { Get(handle)?.Shutdown(); } catch { }
    }

    [UnmanagedCallersOnly(EntryPoint = "tf_set_option")]
    public static void SetOption(nint handle, byte* keyUtf8, byte* valUtf8)
    {
        try { Get(handle)?.SetOption(ReadUtf8(keyUtf8), ReadUtf8(valUtf8)); } catch { }
    }

    [UnmanagedCallersOnly(EntryPoint = "tf_get_memory_size")]
    public static nuint GetMemorySize(nint handle, uint domain)
    {
        try { return Get(handle)?.GetMemorySize(domain) ?? 0; } catch { return 0; }
    }

    [UnmanagedCallersOnly(EntryPoint = "tf_read_memory")]
    public static nuint ReadMemory(nint handle, uint domain, uint address, byte* outBuf, nuint size)
    {
        try { return Get(handle)?.ReadMemory(domain, address, outBuf, size) ?? 0; } catch { return 0; }
    }

    [UnmanagedCallersOnly(EntryPoint = "tf_write_memory")]
    public static nuint WriteMemory(nint handle, uint domain, uint address, byte* inBuf, nuint size)
    {
        try { return Get(handle)?.WriteMemory(domain, address, inBuf, size) ?? 0; } catch { return 0; }
    }

    [UnmanagedCallersOnly(EntryPoint = "tf_get_save_size")]
    public static nuint GetSaveSize(nint handle)
    {
        try { return Get(handle)?.GetSaveSize() ?? 0; } catch { return 0; }
    }

    [UnmanagedCallersOnly(EntryPoint = "tf_export_save")]
    public static int ExportSave(nint handle, byte* outBuf, nuint maxSize)
    {
        try { return (Get(handle)?.ExportSave(outBuf, maxSize) ?? false) ? 1 : 0; } catch { return 0; }
    }

    [UnmanagedCallersOnly(EntryPoint = "tf_import_save")]
    public static int ImportSave(nint handle, byte* inBuf, nuint size)
    {
        try { return (Get(handle)?.ImportSave(inBuf, size) ?? false) ? 1 : 0; } catch { return 0; }
    }
}
