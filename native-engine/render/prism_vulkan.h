#pragma once

#include "bitprism_runtime.h"
#include "prism_driver_loader.h"

#include <android/asset_manager.h>
#include <android/native_window.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace bitprism::render {

enum class PrismPreset : uint32_t {
    Pure     = 0,
    Balanced = 1,
    Ultra    = 2
};

struct PrismRenderSettings {
    std::atomic<uint32_t> presetMode{static_cast<uint32_t>(PrismPreset::Ultra)};
    std::atomic<bool> enablePbrNormals{true};
    std::atomic<bool> enableRadianceGi{true};
    std::atomic<bool> enableWaterSsr{true};
    std::atomic<bool> handheldSession{false};
    std::atomic<bool> nativeZelda2Session{false};
    std::atomic<bool> dualScreenActive{false};
};

class PrismVulkanCompositor {
public:
    PrismVulkanCompositor() = default;
    ~PrismVulkanCompositor() { shutdown(); }

    PrismVulkanCompositor(const PrismVulkanCompositor&) = delete;
    PrismVulkanCompositor& operator=(const PrismVulkanCompositor&) = delete;

    bool init(AAssetManager* assetManager, const CustomDriverConfig& driverCfg);
    bool attachWindow(ANativeWindow* window);
    void resize(uint32_t width, uint32_t height);
    void detachWindow();
    void shutdown();

    bool renderLayeredFrame(const LayeredVideoFrame& scene);

    PrismRenderSettings& settings() { return m_settings; }
    std::string activeDriverAndGpuLabel() const;
    uint32_t loadedShaderCount() const { return m_loadedShaders; }

private:
    struct GpuImage {
        VkImage        image  = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView    view   = VK_NULL_HANDLE;
        VkFormat       format = VK_FORMAT_UNDEFINED;
        uint32_t       width  = 0;
        uint32_t       height = 0;
        VkImageLayout  layout = VK_IMAGE_LAYOUT_UNDEFINED;
    };

    struct GpuBuffer {
        VkBuffer       buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        void*          mapped = nullptr;
        VkDeviceSize   size   = 0;
    };

    struct alignas(16) GpuPointLight {
        float posRadiusIntensity[4];
        float colorFlags[4];
    };

    static constexpr uint32_t kCanvasW = 512;
    static constexpr uint32_t kCanvasH = 240;
    static constexpr uint32_t kCascadeW = 256;
    static constexpr uint32_t kCascadeH = 128;
    static constexpr uint32_t kCascadeCount = 4;
    static constexpr uint32_t kMaxLights = 32;
    static constexpr uint32_t kFramesInFlight = 2;

    bool createInstance();
    bool pickDeviceAndCreateLogicalDevice();
    bool createSamplersAndCommandPool();
    bool loadAllShaderModules(AAssetManager* assetManager);
    bool createSceneResources();
    bool createComputeResources();
    bool createPipelinesAndDescriptors();
    bool createSwapchainResources();
    void destroySwapchainResources();

    uint32_t findMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const;
    bool createImage(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, GpuImage& out);
    void destroyImage(GpuImage& img);
    bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, GpuBuffer& out);
    void destroyBuffer(GpuBuffer& buf);
    VkShaderModule loadShaderAsset(AAssetManager* mgr, const char* path);
    VkRenderPass createColorRenderPass(const std::vector<VkFormat>& formats, VkImageLayout finalLayout);
    VkFramebuffer createFramebuffer(VkRenderPass rp, const std::vector<VkImageView>& views, uint32_t w, uint32_t h);
    VkPipeline createFullscreenPipeline(VkRenderPass rp, VkPipelineLayout layout, VkShaderModule frag, uint32_t colorAttachments, VkShaderModule vert = VK_NULL_HANDLE);
    void transitionImage(VkCommandBuffer cmd, GpuImage& img, VkImageLayout newLayout,
                         VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage,
                         VkAccessFlags srcAccess, VkAccessFlags dstAccess);
    void uploadLayerTexture(VkCommandBuffer cmd, GpuImage& img, size_t stagingOffset,
                            const void* srcData, uint32_t srcW, uint32_t srcH, uint32_t srcPitch, uint32_t bpp);

    PrismDriverLoader m_driver;
    PrismRenderSettings m_settings;
    mutable std::mutex m_renderMutex;

    VkInstance       m_instance       = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
    VkDevice         m_device         = VK_NULL_HANDLE;
    VkQueue          m_queue          = VK_NULL_HANDLE;
    uint32_t         m_queueFamily    = 0;
    std::string      m_gpuName        = "Unknown GPU";
    bool             m_supportsAstc   = false;
    bool             m_supportsGiCompute = false;

    VkSurfaceKHR     m_surface        = VK_NULL_HANDLE;
    ANativeWindow*   m_window         = nullptr;
    VkSwapchainKHR   m_swapchain      = VK_NULL_HANDLE;
    VkFormat         m_swapFormat     = VK_FORMAT_R8G8B8A8_UNORM;
    VkExtent2D       m_swapExtent     = {0, 0};
    std::vector<VkImage>       m_swapImages;
    std::vector<VkImageView>   m_swapViews;
    std::vector<VkFramebuffer> m_swapFramebuffers;

    VkCommandPool    m_cmdPool        = VK_NULL_HANDLE;
    VkSampler        m_nearestSampler = VK_NULL_HANDLE;
    VkSampler        m_linearSampler  = VK_NULL_HANDLE;
    VkDescriptorPool m_descPool       = VK_NULL_HANDLE;

    // All 11 SPIR-V shader modules
    VkShaderModule m_shFullscreenVert   = VK_NULL_HANDLE;
    VkShaderModule m_shGBufferBaseFrag  = VK_NULL_HANDLE;
    VkShaderModule m_shPbrTileVert      = VK_NULL_HANDLE;
    VkShaderModule m_shPbrTileFrag      = VK_NULL_HANDLE;
    VkShaderModule m_shWaterFrag        = VK_NULL_HANDLE;
    VkShaderModule m_shJfaComp          = VK_NULL_HANDLE;
    VkShaderModule m_shRadianceComp     = VK_NULL_HANDLE;
    VkShaderModule m_shDeferredPbrFrag  = VK_NULL_HANDLE;
    VkShaderModule m_shKawaseDownFrag   = VK_NULL_HANDLE;
    VkShaderModule m_shKawaseUpFrag     = VK_NULL_HANDLE;
    VkShaderModule m_shHandheldReliefVert = VK_NULL_HANDLE;
    VkShaderModule m_shTonemapAgxFrag   = VK_NULL_HANDLE;
    uint32_t       m_loadedShaders      = 0;

    // Input streaming layers (uploaded per frame)
    GpuImage m_texBackdropFar;
    GpuImage m_texWorldLow;
    GpuImage m_texSprites;
    GpuImage m_texForeground;
    GpuImage m_texEffect;
    GpuImage m_texHud;
    GpuImage m_texMaterialMask;
    GpuImage m_texDummyNormal;

    // G-Buffer + Water ping-pong + HDR + Bloom
    GpuImage m_gAlbedo0;
    GpuImage m_gNrm0;
    GpuImage m_gEmisMat;
    GpuImage m_gAlbedo1;
    GpuImage m_gNrm1;
    GpuImage m_hdrColor;
    GpuImage m_bloomDown[3]; // 1/2, 1/4, 1/8
    GpuImage m_bloomUp[2];   // 1/4, 1/2

    // Compute GI targets (JFA SDF + Radiance Cascades ping-pong)
    GpuImage m_jfaSeed[2];
    GpuImage m_sdfDist;
    GpuImage m_cascade[2];

    // Buffers (staging + point lights)
    GpuBuffer m_staging[kFramesInFlight];
    GpuBuffer m_lightsBuf[kFramesInFlight];

    // RenderPasses & Framebuffers
    VkRenderPass  m_rpGBuffer   = VK_NULL_HANDLE;
    VkRenderPass  m_rpWater     = VK_NULL_HANDLE;
    VkRenderPass  m_rpHdrSingle = VK_NULL_HANDLE;
    VkRenderPass  m_rpSwapchain = VK_NULL_HANDLE;

    VkFramebuffer m_fbGBuffer   = VK_NULL_HANDLE;
    VkFramebuffer m_fbWater     = VK_NULL_HANDLE;
    VkFramebuffer m_fbDeferred  = VK_NULL_HANDLE;
    VkFramebuffer m_fbBloomDown[3]{};
    VkFramebuffer m_fbBloomUp[2]{};

    // Layouts, Descriptor Sets & Pipelines
    VkDescriptorSetLayout m_dslGBuffer = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_dslWater   = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_dslJfa     = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_dslRc      = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_dslDeferred = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_dslBloom   = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_dslTonemap = VK_NULL_HANDLE;

    VkPipelineLayout m_plGBuffer   = VK_NULL_HANDLE;
    VkPipelineLayout m_plWater     = VK_NULL_HANDLE;
    VkPipelineLayout m_plJfa       = VK_NULL_HANDLE;
    VkPipelineLayout m_plRc        = VK_NULL_HANDLE;
    VkPipelineLayout m_plDeferred  = VK_NULL_HANDLE;
    VkPipelineLayout m_plBloomDown = VK_NULL_HANDLE;
    VkPipelineLayout m_plBloomUp   = VK_NULL_HANDLE;
    VkPipelineLayout m_plTonemap   = VK_NULL_HANDLE;

    VkPipeline m_pipeGBuffer   = VK_NULL_HANDLE;
    VkPipeline m_pipeWater     = VK_NULL_HANDLE;
    VkPipeline m_pipeJfa       = VK_NULL_HANDLE;
    VkPipeline m_pipeRc        = VK_NULL_HANDLE;
    VkPipeline m_pipeDeferred  = VK_NULL_HANDLE;
    VkPipeline m_pipeBloomDown = VK_NULL_HANDLE;
    VkPipeline m_pipeBloomUp   = VK_NULL_HANDLE;
    VkPipeline m_pipeHandheldRelief = VK_NULL_HANDLE;
    VkPipeline m_pipeTonemap   = VK_NULL_HANDLE;

    VkDescriptorSet m_dsGBuffer   = VK_NULL_HANDLE;
    VkDescriptorSet m_dsWater     = VK_NULL_HANDLE;
    VkDescriptorSet m_dsJfa[2]{};      // [0]: seed0->seed1, [1]: seed1->seed0
    VkDescriptorSet m_dsRc[2]{};       // [0]: upper=c1->out=c0, [1]: upper=c0->out=c1
    VkDescriptorSet m_dsDeferred[kFramesInFlight]{};
    VkDescriptorSet m_dsBloomDown[3]{}; // reads hdr, down0, down1
    VkDescriptorSet m_dsBloomUp[2]{};   // reads down2, up1
    VkDescriptorSet m_dsTonemap   = VK_NULL_HANDLE;

    // Frame sync
    VkCommandBuffer m_cmdBufs[kFramesInFlight]{};
    VkSemaphore     m_imgAvail[kFramesInFlight]{};
    VkSemaphore     m_renderDone[kFramesInFlight]{};
    VkFence         m_inFlight[kFramesInFlight]{};
    uint32_t        m_frameIndex = 0;
    float           m_elapsedSec = 0.0f;
    bool            m_initialized = false;
    bool            m_needResize  = false;
};

} // namespace bitprism::render
