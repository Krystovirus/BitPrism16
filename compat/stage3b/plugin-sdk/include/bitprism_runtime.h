#pragma once

#include <cstddef>
#include <cstdint>

#if defined(_WIN32)
#define BP_PLUGIN_EXPORT extern "C" __declspec(dllexport)
#else
#define BP_PLUGIN_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace bitprism {

constexpr uint32_t kRuntimeAbiVersion = 2;

enum class RuntimeType : uint32_t {
    Emulator   = 0,
    NativePort = 1
};

enum class PixelFormat : uint32_t {
    RGBA8888 = 0,
    RGB565   = 1
};

enum CapabilityFlags : uint32_t {
    CAP_NONE            = 0,
    CAP_WIDESCREEN      = 1u << 0, // 16:9 / 20:9 widescreen viewport
    CAP_HD_PACKS        = 1u << 1, // HD/PBR tile atlas replacement
    CAP_LAYERED_RENDER  = 1u << 2, // Z-priority resolved layers for Vulkan compositor
    CAP_PBR_TILE_STREAM = 1u << 3, // Per-tile hash stream for UHD PBR instancing
    CAP_SAVE_STATES     = 1u << 4, // Fast save states
    CAP_MODS_SUPPORTED  = 1u << 5, // Safe operation with ROM hacks & translations
    CAP_MEMORY_ACCESS   = 1u << 6,  // Live WRAM/SRAM access for 2nd-screen Companion UI & GI hooks
    CAP_SECONDARY_FRAME = 1u << 7  // Optional bp_get_secondary_frame_v1 export
};

// Memory domains exposed for Companion UI (20 Hz WRAM polling) & RAM lighting hooks
enum class MemoryDomain : uint32_t {
    WRAM  = 0, // Main console RAM (NES 0x0000-0x07FF / SNES 7E0000-7FFFFF)
    SRAM  = 1, // Battery-backed cartridge save RAM
    VRAM  = 2, // Video RAM (tiles, tilemaps)
    OAM   = 3, // Object attribute memory (sprites)
    CGRAM = 4  // Palette memory (day/night/flash state detection)
};

// Semantic Z-priority bands consumed by PrismVulkanCompositor
enum class LayerKind : uint32_t {
    BackgroundFar  = 0, // Distant parallax / behind-BG NES sprites (zOrder ~ 0)
    BackgroundMain = 1, // Primary low-priority world: ground, walls, water, lava (zOrder ~ 10)
    Sprites        = 2, // Main OBJ sprites: player, enemies, items (zOrder ~ 20)
    Foreground     = 3, // High-priority canopies/archways (BG1/BG2 prio=1) occluding sprites (zOrder ~ 30)
    Effect         = 4, // SNES Subscreen Color Math: lantern cones, Lost Woods fog, additive/subtractive windows (zOrder ~ 40)
    Hud            = 5  // Top HUD (BG3 prio=1 / NES split HUD) — auto-hidden when dualScreenActive (zOrder ~ 100)
};

// Blend mode for Effect / ColorMathSubscreen layers (SNES CGWSEL/CGADSUB support)
enum class LayerBlendMode : uint32_t {
    Alpha           = 0,
    Additive        = 1,
    SubtractiveHalf = 2
};

// Per-pixel / per-tile physical material tags (1 byte in MaterialMask)
enum class MaterialTag : uint8_t {
    Default         = 0, // Standard opaque diffuse (Sobel auto-normal or PBR atlas)
    WaterReflective = 1, // Animated world-locked water: normal ripples, caustics, sprite SSR
    LavaEmissive    = 2, // Self-lit lava: bloom + 2D Radiance Cascades light emitter
    SolidOccluder   = 3, // Wall/pillar: casts 2D shadows in JFA SDF + Radiance Cascades
    FoliageWind     = 4, // Grass/leaves: soft animated wind sway
    IceReflective   = 5, // Ice/mirror floor: sharp low-roughness reflection
    Metallic        = 6, // Armor/grates/mechanisms: high specular/metallic BRDF
    EmissiveLight   = 7  // Torches/crystals/magic: point GI emitter
};

// Standardized digital input bitmask shared between Kotlin UI, gamepads, and plugins
enum InputButtonBits : uint32_t {
    BTN_UP     = 1u << 0,
    BTN_DOWN   = 1u << 1,
    BTN_LEFT   = 1u << 2,
    BTN_RIGHT  = 1u << 3,
    BTN_A      = 1u << 4,
    BTN_B      = 1u << 5,
    BTN_X      = 1u << 6,
    BTN_Y      = 1u << 7,
    BTN_L      = 1u << 8,
    BTN_R      = 1u << 9,
    BTN_START  = 1u << 10,
    BTN_SELECT = 1u << 11
};

struct RuntimeInfo {
    const char* id;
    const char* name;
    const char* version;
    RuntimeType type;
    uint32_t capabilities;
};

struct RuntimeConfig {
    const char* saveDir;
    const char* hdPackDir;
    const char* profileJson;
    float targetAspectRatio;
    bool enableWidescreen;
    bool dualScreenActive;
};

struct VideoFrame {
    const void* data;
    uint32_t width;
    uint32_t height;
    uint32_t pitch; // Bytes per row
    PixelFormat format;
};

// Tile stream instance for crisp instanced UHD PBR replacement
struct TileInstance {
    uint64_t tileHash;
    float screenX;
    float screenY;
    float width;
    float height;
    uint16_t paletteIndex;
    uint8_t materialTag;
    uint8_t flipFlags; // bit 0: FlipH, bit 1: FlipV
};

struct RenderLayer {
    LayerKind kind;
    LayerBlendMode blendMode;
    uint8_t hardwareIndex;   // Hint: SNES 0..3=BG1..4, 4=OBJ, 5=ColorMath; NES 0=BG, 4=OAM
    int16_t zOrder;          // Compositing order (ascending)
    float scrollX;           // World camera scroll X (keeps water/PBR world-locked)
    float scrollY;

    VideoFrame colorBuffer;  // RGBA8888 with alpha

    const uint8_t* materialMask;
    uint32_t materialMaskPitch;

    const TileInstance* pbrTiles;
    uint32_t pbrTileCount;
};

// Analytical 2D point light (from native port or WRAM lighting hook)
struct PointLight2D {
    float x;
    float y;
    float radius;
    float intensity;
    float r;
    float g;
    float b;
    bool castShadows;
};

struct LayeredVideoFrame {
    uint32_t canvasWidth;
    uint32_t canvasHeight;

    const RenderLayer* layers;
    uint32_t layerCount;

    const PointLight2D* lights;
    uint32_t lightCount;

    float ambientR;
    float ambientG;
    float ambientB;
    float ambientIntensity;
};

struct InputState {
    uint32_t buttons;
    int16_t leftStickX;
    int16_t leftStickY;
};

struct HostCallbacks {
    void (*onVideoFrame)(const VideoFrame& frame, void* userData);
    void (*onLayeredFrame)(const LayeredVideoFrame& scene, void* userData);
    void (*onAudioSamples)(const int16_t* stereoPcm, size_t frameCount, uint32_t sampleRate, void* userData);
    void (*onLog)(int level, const char* message, void* userData);
    void* userData;
};

class IRuntime {
public:
    virtual ~IRuntime() = default;

    virtual RuntimeInfo getInfo() const = 0;

    // Lifecycle
    virtual bool init(const RuntimeConfig& config, const HostCallbacks& callbacks) = 0;
    virtual bool loadGame(const uint8_t* romData, size_t romSize, const char* romPath) = 0;
    virtual void runFrame(const InputState& input) = 0;
    virtual void reset() = 0;
    virtual void shutdown() = 0;

    // Hot runtime options & layer visibility
    virtual void setOption(const char* key, const char* value) = 0;
    virtual void setLayerVisible(uint8_t hardwareIndex, bool visible) {
        (void)hardwareIndex;
        (void)visible;
    }

    // Memory access for Companion UI & RAM lighting hooks
    virtual size_t getMemorySize(MemoryDomain domain) const {
        (void)domain;
        return 0;
    }
    virtual size_t readMemory(MemoryDomain domain, uint32_t address,
                              uint8_t* outBuffer, size_t size) const {
        (void)domain; (void)address; (void)outBuffer; (void)size;
        return 0;
    }
    virtual size_t writeMemory(MemoryDomain domain, uint32_t address,
                               const uint8_t* inBuffer, size_t size) {
        (void)domain; (void)address; (void)inBuffer; (void)size;
        return 0;
    }

    // Unified save migration (SRM <-> Native)
    virtual size_t getSaveDataSize() const = 0;
    virtual bool exportSaveData(uint8_t* outBuffer, size_t maxSize) const = 0;
    virtual bool importSaveData(const uint8_t* inBuffer, size_t size) = 0;
};

} // namespace bitprism

extern "C" {
    using CreateRuntimeFn  = bitprism::IRuntime* (*)();
    using DestroyRuntimeFn = void (*)(bitprism::IRuntime*);
    using GetAbiVersionFn  = uint32_t (*)();
}
