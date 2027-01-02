#include "prism_vulkan.h"
#include "zelda2_lighting.h"

#include <android/log.h>

#include <algorithm>
#include <cstring>

#define VK_LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "PrismVulkan", __VA_ARGS__)
#define VK_LOGW(...) __android_log_print(ANDROID_LOG_WARN,  "PrismVulkan", __VA_ARGS__)
#define VK_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "PrismVulkan", __VA_ARGS__)

namespace bitprism::render {

namespace {
struct BaseGBufferPC { float texelX, texelY, autoNormalStrength, emissiveBoost; };
struct WaterPC {
    float scrollX, scrollY, canvasW, canvasH, time, tileWorldScale, waveStrength, causticStrength;
    uint32_t enableWaterSsr, useProceduralNormal;
};
struct JfaPC { uint32_t w, h, stage; int32_t stepSize; };
struct CascadePC {
    uint32_t gridW, gridH;
    float sceneW, sceneH;
    float ambR, ambG, ambB, ambA;
    uint32_t cascadeIndex, cascadeCount;
    float baseInterval;
};
struct DeferredPC {
    float canvasW, canvasH;
    uint32_t gridW, gridH, lightCount, flags;
    float giStrength, lightHeightZ, spriteReliefStr, spriteShadowStr;
};
struct KawaseDownPC { float texelX, texelY, offset, threshold, softKnee; uint32_t isFirstPass; };
struct KawaseUpPC   { float texelX, texelY, offset, pad0; };
struct TonemapPC    { float exposure, bloomIntensity, saturation; uint32_t presetMode; float uvScaleX, uvScaleY; uint32_t pixelFlags; };

constexpr uint32_t kFlagDualScreen  = 1u << 0;
constexpr uint32_t kFlagPbrNormal   = 1u << 1;
constexpr uint32_t kFlagRadianceGi  = 1u << 2;
constexpr uint32_t kFlagFxAdditive  = 1u << 3;
constexpr uint32_t kFlagFxSubHalf   = 1u << 4;
constexpr uint32_t kFlagZelda2Pixels = 1u << 5;
} // namespace

bool PrismVulkanCompositor::init(AAssetManager* assetManager, const CustomDriverConfig& driverCfg) {
    std::lock_guard<std::mutex> lock(m_renderMutex);
    if (m_initialized) return true;

    if (!m_driver.initialize(driverCfg)) return false;
    if (!createInstance()) return false;
    if (!pickDeviceAndCreateLogicalDevice()) return false;
    if (!createSamplersAndCommandPool()) return false;
    if (!loadAllShaderModules(assetManager)) return false;
    if (!createSceneResources()) return false;
    if (m_supportsGiCompute) {
        if (!createComputeResources()) {
            VK_LOGW("Compute GI resource init failed; disabling Radiance Cascades fallback");
            m_supportsGiCompute = false;
        }
    }
    if (!createPipelinesAndDescriptors()) return false;

    m_initialized = true;
    VK_LOGI("PrismVulkan ready | Driver=%s | Active GPU=%s | Shaders=%u/11 | ASTC=%d | ComputeGI=%d",
            m_driver.activeDriverLabel().c_str(), m_gpuName.c_str(),
            m_loadedShaders, m_supportsAstc ? 1 : 0, m_supportsGiCompute ? 1 : 0);
    return true;
}

bool PrismVulkanCompositor::createInstance() {
    auto& vk = m_driver.vk();
    VkApplicationInfo appInfo{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    appInfo.pApplicationName = "BitPrism16";
    appInfo.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.pEngineName = "PrismVulkan";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_1;

    const char* exts[] = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_ANDROID_SURFACE_EXTENSION_NAME
    };

    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &appInfo;
    ci.enabledExtensionCount = 2;
    ci.ppEnabledExtensionNames = exts;

    VkResult res = vk.vkCreateInstance(&ci, nullptr, &m_instance);
    if (res != VK_SUCCESS) {
        VK_LOGE("vkCreateInstance failed: %d", res);
        return false;
    }
    return m_driver.loadInstanceFunctions(m_instance);
}

bool PrismVulkanCompositor::pickDeviceAndCreateLogicalDevice() {
    auto& vk = m_driver.vk();
    uint32_t devCount = 0;
    vk.vkEnumeratePhysicalDevices(m_instance, &devCount, nullptr);
    if (devCount == 0) {
        VK_LOGE("No Vulkan physical devices found");
        return false;
    }
    std::vector<VkPhysicalDevice> devs(devCount);
    vk.vkEnumeratePhysicalDevices(m_instance, &devCount, devs.data());
    m_physicalDevice = devs[0];

    VkPhysicalDeviceProperties props{};
    vk.vkGetPhysicalDeviceProperties(m_physicalDevice, &props);
    m_gpuName = props.deviceName;

    VkPhysicalDeviceFeatures supported{};
    vk.vkGetPhysicalDeviceFeatures(m_physicalDevice, &supported);
    m_supportsAstc = (supported.textureCompressionASTC_LDR == VK_TRUE);

    // Check R16F / RG16F / RGBA16F storage image support for JFA + Radiance Cascades
    auto hasStorage = [&](VkFormat fmt) {
        VkFormatProperties fp{};
        vk.vkGetPhysicalDeviceFormatProperties(m_physicalDevice, fmt, &fp);
        return (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) != 0 &&
               (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) != 0;
    };
    m_supportsGiCompute = hasStorage(VK_FORMAT_R16G16_SFLOAT) &&
                          hasStorage(VK_FORMAT_R16_SFLOAT) &&
                          hasStorage(VK_FORMAT_R16G16B16A16_SFLOAT);

    uint32_t qCount = 0;
    vk.vkGetPhysicalDeviceQueueFamilyProperties(m_physicalDevice, &qCount, nullptr);
    std::vector<VkQueueFamilyProperties> qProps(qCount);
    vk.vkGetPhysicalDeviceQueueFamilyProperties(m_physicalDevice, &qCount, qProps.data());
    m_queueFamily = UINT32_MAX;
    for (uint32_t i = 0; i < qCount; ++i) {
        if ((qProps[i].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) ==
            (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) {
            m_queueFamily = i;
            break;
        }
    }
    if (m_queueFamily == UINT32_MAX) {
        for (uint32_t i = 0; i < qCount; ++i) {
            if (qProps[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                m_queueFamily = i;
                m_supportsGiCompute = false;
                break;
            }
        }
    }
    if (m_queueFamily == UINT32_MAX) {
        VK_LOGE("No graphics queue family found");
        return false;
    }

    float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = m_queueFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;

    VkPhysicalDeviceFeatures features{};
    features.textureCompressionASTC_LDR = m_supportsAstc ? VK_TRUE : VK_FALSE;

    const char* devExts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = 1;
    dci.ppEnabledExtensionNames = devExts;
    dci.pEnabledFeatures = &features;

    VkResult res = vk.vkCreateDevice(m_physicalDevice, &dci, nullptr, &m_device);
    if (res != VK_SUCCESS) {
        VK_LOGE("vkCreateDevice failed: %d", res);
        return false;
    }
    if (!m_driver.loadDeviceFunctions(m_device)) return false;
    vk.vkGetDeviceQueue(m_device, m_queueFamily, 0, &m_queue);
    return true;
}

bool PrismVulkanCompositor::createSamplersAndCommandPool() {
    auto& vk = m_driver.vk();
    VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpci.queueFamilyIndex = m_queueFamily;
    cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    if (vk.vkCreateCommandPool(m_device, &cpci, nullptr, &m_cmdPool) != VK_SUCCESS) return false;

    VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cbai.commandPool = m_cmdPool;
    cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbai.commandBufferCount = kFramesInFlight;
    if (vk.vkAllocateCommandBuffers(m_device, &cbai, m_cmdBufs) != VK_SUCCESS) return false;

    VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (uint32_t i = 0; i < kFramesInFlight; ++i) {
        if (vk.vkCreateSemaphore(m_device, &sci, nullptr, &m_imgAvail[i]) != VK_SUCCESS) return false;
        if (vk.vkCreateSemaphore(m_device, &sci, nullptr, &m_renderDone[i]) != VK_SUCCESS) return false;
        if (vk.vkCreateFence(m_device, &fci, nullptr, &m_inFlight[i]) != VK_SUCCESS) return false;
    }

    auto mkSampler = [&](VkFilter filter, VkSamplerAddressMode addr, VkSampler& out) {
        VkSamplerCreateInfo ci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        ci.magFilter = filter;
        ci.minFilter = filter;
        ci.addressModeU = addr;
        ci.addressModeV = addr;
        ci.addressModeW = addr;
        ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        return vk.vkCreateSampler(m_device, &ci, nullptr, &out) == VK_SUCCESS;
    };
    return mkSampler(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, m_nearestSampler) &&
           mkSampler(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, m_linearSampler);
}

VkShaderModule PrismVulkanCompositor::loadShaderAsset(AAssetManager* mgr, const char* path) {
    if (!mgr) return VK_NULL_HANDLE;
    AAsset* asset = AAssetManager_open(mgr, path, AASSET_MODE_BUFFER);
    if (!asset) {
        VK_LOGE("Missing shader asset: %s", path);
        return VK_NULL_HANDLE;
    }
    const off_t len = AAsset_getLength(asset);
    std::vector<uint32_t> words((static_cast<size_t>(len) + 3u) / 4u);
    AAsset_read(asset, words.data(), static_cast<size_t>(len));
    AAsset_close(asset);

    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = static_cast<size_t>(len);
    ci.pCode = words.data();

    VkShaderModule mod = VK_NULL_HANDLE;
    if (m_driver.vk().vkCreateShaderModule(m_device, &ci, nullptr, &mod) != VK_SUCCESS) {
        VK_LOGE("vkCreateShaderModule failed for %s", path);
        return VK_NULL_HANDLE;
    }
    ++m_loadedShaders;
    return mod;
}

bool PrismVulkanCompositor::loadAllShaderModules(AAssetManager* mgr) {
    m_loadedShaders = 0;
    m_shFullscreenVert  = loadShaderAsset(mgr, "shaders/fullscreen.vert.spv");
    m_shGBufferBaseFrag = loadShaderAsset(mgr, "shaders/prism_gbuffer_base.frag.spv");
    m_shPbrTileVert     = loadShaderAsset(mgr, "shaders/prism_pbr_tile.vert.spv");
    m_shPbrTileFrag     = loadShaderAsset(mgr, "shaders/prism_pbr_tile.frag.spv");
    m_shWaterFrag       = loadShaderAsset(mgr, "shaders/prism_water.frag.spv");
    m_shJfaComp         = loadShaderAsset(mgr, "shaders/prism_jfa_sdf.comp.spv");
    m_shRadianceComp    = loadShaderAsset(mgr, "shaders/prism_radiance_cascades.comp.spv");
    m_shDeferredPbrFrag = loadShaderAsset(mgr, "shaders/prism_deferred_pbr.frag.spv");
    m_shKawaseDownFrag  = loadShaderAsset(mgr, "shaders/prism_kawase_down.frag.spv");
    m_shKawaseUpFrag    = loadShaderAsset(mgr, "shaders/prism_kawase_up.frag.spv");
    m_shTonemapAgxFrag  = loadShaderAsset(mgr, "shaders/prism_tonemap_agx.frag.spv");
    const bool baseComplete = m_loadedShaders == 11u;
    m_shHandheldReliefVert = loadShaderAsset(mgr, "shaders/prism_handheld_relief.vert.spv");
    return baseComplete; // old modes still work if the optional geometry shader cannot load
}

uint32_t PrismVulkanCompositor::findMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const {
    VkPhysicalDeviceMemoryProperties mp{};
    m_driver.vk().vkGetPhysicalDeviceMemoryProperties(m_physicalDevice, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
        if ((typeBits & (1u << i)) && ((mp.memoryTypes[i].propertyFlags & props) == props)) {
            return i;
        }
    }
    return 0;
}

bool PrismVulkanCompositor::createImage(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, GpuImage& out) {
    auto& vk = m_driver.vk();
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = fmt;
    ici.extent = {w, h, 1};
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = usage;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vk.vkCreateImage(m_device, &ici, nullptr, &out.image) != VK_SUCCESS) return false;

    VkMemoryRequirements req{};
    vk.vkGetImageMemoryRequirements(m_device, out.image, &req);
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vk.vkAllocateMemory(m_device, &mai, nullptr, &out.memory) != VK_SUCCESS) return false;
    vk.vkBindImageMemory(m_device, out.image, out.memory, 0);

    VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vci.image = out.image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = fmt;
    vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vk.vkCreateImageView(m_device, &vci, nullptr, &out.view) != VK_SUCCESS) return false;

    out.format = fmt;
    out.width  = w;
    out.height = h;
    out.layout = VK_IMAGE_LAYOUT_UNDEFINED;
    return true;
}

void PrismVulkanCompositor::destroyImage(GpuImage& img) {
    auto& vk = m_driver.vk();
    if (img.view)   vk.vkDestroyImageView(m_device, img.view, nullptr);
    if (img.image)  vk.vkDestroyImage(m_device, img.image, nullptr);
    if (img.memory) vk.vkFreeMemory(m_device, img.memory, nullptr);
    img = {};
}

bool PrismVulkanCompositor::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                                         VkMemoryPropertyFlags props, GpuBuffer& out) {
    auto& vk = m_driver.vk();
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = size;
    bci.usage = usage;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vk.vkCreateBuffer(m_device, &bci, nullptr, &out.buffer) != VK_SUCCESS) return false;

    VkMemoryRequirements req{};
    vk.vkGetBufferMemoryRequirements(m_device, out.buffer, &req);
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = findMemoryType(req.memoryTypeBits, props);
    if (vk.vkAllocateMemory(m_device, &mai, nullptr, &out.memory) != VK_SUCCESS) return false;
    vk.vkBindBufferMemory(m_device, out.buffer, out.memory, 0);
    if (props & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
        vk.vkMapMemory(m_device, out.memory, 0, size, 0, &out.mapped);
    }
    out.size = size;
    return true;
}

void PrismVulkanCompositor::destroyBuffer(GpuBuffer& buf) {
    auto& vk = m_driver.vk();
    if (buf.mapped && buf.memory) vk.vkUnmapMemory(m_device, buf.memory);
    if (buf.buffer) vk.vkDestroyBuffer(m_device, buf.buffer, nullptr);
    if (buf.memory) vk.vkFreeMemory(m_device, buf.memory, nullptr);
    buf = {};
}

bool PrismVulkanCompositor::createSceneResources() {
    const VkImageUsageFlags sampledUpload = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const VkImageUsageFlags colorTarget   = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;

    bool ok = true;
    ok &= createImage(kCanvasW, kCanvasH, VK_FORMAT_R8G8B8A8_UNORM, sampledUpload, m_texBackdropFar);
    ok &= createImage(kCanvasW, kCanvasH, VK_FORMAT_R8G8B8A8_UNORM, sampledUpload, m_texWorldLow);
    ok &= createImage(kCanvasW, kCanvasH, VK_FORMAT_R8G8B8A8_UNORM, sampledUpload, m_texSprites);
    ok &= createImage(kCanvasW, kCanvasH, VK_FORMAT_R8G8B8A8_UNORM, sampledUpload, m_texForeground);
    ok &= createImage(kCanvasW, kCanvasH, VK_FORMAT_R8G8B8A8_UNORM, sampledUpload, m_texEffect);
    ok &= createImage(kCanvasW, kCanvasH, VK_FORMAT_R8G8B8A8_UNORM, sampledUpload, m_texHud);
    ok &= createImage(kCanvasW, kCanvasH, VK_FORMAT_R8_UNORM,       sampledUpload, m_texMaterialMask);
    ok &= createImage(4, 4, VK_FORMAT_R8G8B8A8_UNORM,               sampledUpload, m_texDummyNormal);

    ok &= createImage(kCanvasW, kCanvasH, VK_FORMAT_R8G8B8A8_UNORM,      colorTarget, m_gAlbedo0);
    ok &= createImage(kCanvasW, kCanvasH, VK_FORMAT_R8G8B8A8_UNORM,      colorTarget, m_gNrm0);
    ok &= createImage(kCanvasW, kCanvasH, VK_FORMAT_R16G16B16A16_SFLOAT, colorTarget, m_gEmisMat);
    ok &= createImage(kCanvasW, kCanvasH, VK_FORMAT_R8G8B8A8_UNORM,      colorTarget, m_gAlbedo1);
    ok &= createImage(kCanvasW, kCanvasH, VK_FORMAT_R8G8B8A8_UNORM,      colorTarget, m_gNrm1);
    ok &= createImage(kCanvasW, kCanvasH, VK_FORMAT_R16G16B16A16_SFLOAT, colorTarget, m_hdrColor);

    const uint32_t bw[3] = {kCanvasW / 2, kCanvasW / 4, kCanvasW / 8};
    const uint32_t bh[3] = {kCanvasH / 2, kCanvasH / 4, kCanvasH / 8};
    for (int i = 0; i < 3; ++i) ok &= createImage(bw[i], bh[i], VK_FORMAT_R16G16B16A16_SFLOAT, colorTarget, m_bloomDown[i]);
    ok &= createImage(bw[1], bh[1], VK_FORMAT_R16G16B16A16_SFLOAT, colorTarget, m_bloomUp[0]);
    ok &= createImage(bw[0], bh[0], VK_FORMAT_R16G16B16A16_SFLOAT, colorTarget, m_bloomUp[1]);

    // Staging buffer holds 6 RGBA layers + 1 R8 material mask per frame (~2.6 MB)
    const VkDeviceSize stagingSize = static_cast<VkDeviceSize>(kCanvasW) * kCanvasH * (6 * 4 + 1) + 4096;
    const VkMemoryPropertyFlags hostMem = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (uint32_t i = 0; i < kFramesInFlight; ++i) {
        ok &= createBuffer(stagingSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, hostMem, m_staging[i]);
        ok &= createBuffer(sizeof(GpuPointLight) * kMaxLights, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostMem, m_lightsBuf[i]);
    }
    return ok;
}

bool PrismVulkanCompositor::createComputeResources() {
    const VkImageUsageFlags storageSampled = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    bool ok = true;
    ok &= createImage(kCanvasW,  kCanvasH,  VK_FORMAT_R16G16_SFLOAT,       storageSampled, m_jfaSeed[0]);
    ok &= createImage(kCanvasW,  kCanvasH,  VK_FORMAT_R16G16_SFLOAT,       storageSampled, m_jfaSeed[1]);
    ok &= createImage(kCanvasW,  kCanvasH,  VK_FORMAT_R16_SFLOAT,          storageSampled, m_sdfDist);
    ok &= createImage(kCascadeW, kCascadeH, VK_FORMAT_R16G16B16A16_SFLOAT, storageSampled, m_cascade[0]);
    ok &= createImage(kCascadeW, kCascadeH, VK_FORMAT_R16G16B16A16_SFLOAT, storageSampled, m_cascade[1]);
    return ok;
}

VkRenderPass PrismVulkanCompositor::createColorRenderPass(const std::vector<VkFormat>& formats, VkImageLayout finalLayout) {
    std::vector<VkAttachmentDescription> atts(formats.size());
    std::vector<VkAttachmentReference> refs(formats.size());
    for (size_t i = 0; i < formats.size(); ++i) {
        atts[i] = {};
        atts[i].format = formats[i];
        atts[i].samples = VK_SAMPLE_COUNT_1_BIT;
        atts[i].loadOp = finalLayout==VK_IMAGE_LAYOUT_PRESENT_SRC_KHR
            ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        atts[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        atts[i].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        atts[i].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[i].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        atts[i].finalLayout = finalLayout;

        refs[i] = {static_cast<uint32_t>(i), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    }

    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = static_cast<uint32_t>(refs.size());
    sub.pColorAttachments = refs.data();

    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo rpci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rpci.attachmentCount = static_cast<uint32_t>(atts.size());
    rpci.pAttachments = atts.data();
    rpci.subpassCount = 1;
    rpci.pSubpasses = &sub;
    rpci.dependencyCount = 1;
    rpci.pDependencies = &dep;

    VkRenderPass rp = VK_NULL_HANDLE;
    m_driver.vk().vkCreateRenderPass(m_device, &rpci, nullptr, &rp);
    return rp;
}

VkFramebuffer PrismVulkanCompositor::createFramebuffer(VkRenderPass rp, const std::vector<VkImageView>& views,
                                                       uint32_t w, uint32_t h) {
    VkFramebufferCreateInfo ci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    ci.renderPass = rp;
    ci.attachmentCount = static_cast<uint32_t>(views.size());
    ci.pAttachments = views.data();
    ci.width = w;
    ci.height = h;
    ci.layers = 1;
    VkFramebuffer fb = VK_NULL_HANDLE;
    m_driver.vk().vkCreateFramebuffer(m_device, &ci, nullptr, &fb);
    return fb;
}

VkPipeline PrismVulkanCompositor::createFullscreenPipeline(VkRenderPass rp, VkPipelineLayout layout,
                                                           VkShaderModule frag, uint32_t colorAttachments, VkShaderModule vert) {
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert ? vert : m_shFullscreenVert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    std::vector<VkPipelineColorBlendAttachmentState> blendAtts(colorAttachments);
    for (auto& ba : blendAtts) {
        ba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                            VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    }
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = colorAttachments;
    cb.pAttachments = blendAtts.data();

    VkDynamicState dynStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    ds.dynamicStateCount = 2;
    ds.pDynamicStates = dynStates;

    VkGraphicsPipelineCreateInfo pci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pci.stageCount = 2;
    pci.pStages = stages;
    pci.pVertexInputState = &vi;
    pci.pInputAssemblyState = &ia;
    pci.pViewportState = &vp;
    pci.pRasterizationState = &rs;
    pci.pMultisampleState = &ms;
    pci.pColorBlendState = &cb;
    pci.pDynamicState = &ds;
    pci.layout = layout;
    pci.renderPass = rp;

    VkPipeline pipe = VK_NULL_HANDLE;
    m_driver.vk().vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &pci, nullptr, &pipe);
    return pipe;
}

bool PrismVulkanCompositor::createPipelinesAndDescriptors() {
    auto& vk = m_driver.vk();

    // RenderPasses & offscreen framebuffers
    m_rpGBuffer = createColorRenderPass(
        {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R16G16B16A16_SFLOAT},
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    m_rpWater = createColorRenderPass(
        {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM},
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    m_rpHdrSingle = createColorRenderPass(
        {VK_FORMAT_R16G16B16A16_SFLOAT},
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    m_fbGBuffer  = createFramebuffer(m_rpGBuffer,   {m_gAlbedo0.view, m_gNrm0.view, m_gEmisMat.view}, kCanvasW, kCanvasH);
    m_fbWater    = createFramebuffer(m_rpWater,     {m_gAlbedo1.view, m_gNrm1.view}, kCanvasW, kCanvasH);
    m_fbDeferred = createFramebuffer(m_rpHdrSingle, {m_hdrColor.view}, kCanvasW, kCanvasH);
    for (int i = 0; i < 3; ++i)
        m_fbBloomDown[i] = createFramebuffer(m_rpHdrSingle, {m_bloomDown[i].view}, m_bloomDown[i].width, m_bloomDown[i].height);
    for (int i = 0; i < 2; ++i)
        m_fbBloomUp[i]   = createFramebuffer(m_rpHdrSingle, {m_bloomUp[i].view}, m_bloomUp[i].width, m_bloomUp[i].height);

    // Descriptor Pool
    VkDescriptorPoolSize poolSizes[3] = {
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 64},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 16},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 8}
    };
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpci.maxSets = 32;
    dpci.poolSizeCount = 3;
    dpci.pPoolSizes = poolSizes;
    if (vk.vkCreateDescriptorPool(m_device, &dpci, nullptr, &m_descPool) != VK_SUCCESS) return false;

    auto mkDsl = [&](const std::vector<VkDescriptorSetLayoutBinding>& b, VkDescriptorSetLayout& out) {
        VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        ci.bindingCount = static_cast<uint32_t>(b.size());
        ci.pBindings = b.data();
        return vk.vkCreateDescriptorSetLayout(m_device, &ci, nullptr, &out) == VK_SUCCESS;
    };
    auto mkPl = [&](VkDescriptorSetLayout dsl, VkShaderStageFlags pcStage, uint32_t pcSize, VkPipelineLayout& out) {
        VkPushConstantRange pcr{pcStage, 0, pcSize};
        VkPipelineLayoutCreateInfo ci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        ci.setLayoutCount = 1;
        ci.pSetLayouts = &dsl;
        ci.pushConstantRangeCount = 1;
        ci.pPushConstantRanges = &pcr;
        return vk.vkCreatePipelineLayout(m_device, &ci, nullptr, &out) == VK_SUCCESS;
    };
    auto allocDs = [&](VkDescriptorSetLayout dsl) {
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = m_descPool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &dsl;
        VkDescriptorSet ds = VK_NULL_HANDLE;
        vk.vkAllocateDescriptorSets(m_device, &ai, &ds);
        return ds;
    };

    // Pass 1 G-Buffer layout
    mkDsl({
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}
    }, m_dslGBuffer);
    mkPl(m_dslGBuffer, VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(BaseGBufferPC), m_plGBuffer);
    m_pipeGBuffer = createFullscreenPipeline(m_rpGBuffer, m_plGBuffer, m_shGBufferBaseFrag, 3);

    // Pass 2 Water layout
    mkDsl({
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}
    }, m_dslWater);
    mkPl(m_dslWater, VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(WaterPC), m_plWater);
    m_pipeWater = createFullscreenPipeline(m_rpWater, m_plWater, m_shWaterFrag, 2);

    // Pass 3 Compute GI pipelines
    if (m_supportsGiCompute) {
        mkDsl({
            {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}
        }, m_dslJfa);
        mkPl(m_dslJfa, VK_SHADER_STAGE_COMPUTE_BIT, sizeof(JfaPC), m_plJfa);

        mkDsl({
            {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}
        }, m_dslRc);
        mkPl(m_dslRc, VK_SHADER_STAGE_COMPUTE_BIT, sizeof(CascadePC), m_plRc);

        VkComputePipelineCreateInfo cpi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        cpi.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, m_shJfaComp, "main", nullptr};
        cpi.layout = m_plJfa;
        vk.vkCreateComputePipelines(m_device, VK_NULL_HANDLE, 1, &cpi, nullptr, &m_pipeJfa);

        cpi.stage.module = m_shRadianceComp;
        cpi.layout = m_plRc;
        vk.vkCreateComputePipelines(m_device, VK_NULL_HANDLE, 1, &cpi, nullptr, &m_pipeRc);
    }

    // Pass 4 Deferred PBR layout
    std::vector<VkDescriptorSetLayoutBinding> defB;
    for (uint32_t i = 0; i < 8; ++i)
        defB.push_back({i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
    defB.push_back({8, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
    mkDsl(defB, m_dslDeferred);
    mkPl(m_dslDeferred, VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(DeferredPC), m_plDeferred);
    m_pipeDeferred = createFullscreenPipeline(m_rpHdrSingle, m_plDeferred, m_shDeferredPbrFrag, 1);

    // Pass 5a/5b Dual Kawase Bloom
    mkDsl({{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}}, m_dslBloom);
    mkPl(m_dslBloom, VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(KawaseDownPC), m_plBloomDown);
    mkPl(m_dslBloom, VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(KawaseUpPC), m_plBloomUp);
    m_pipeBloomDown = createFullscreenPipeline(m_rpHdrSingle, m_plBloomDown, m_shKawaseDownFrag, 1);
    m_pipeBloomUp   = createFullscreenPipeline(m_rpHdrSingle, m_plBloomUp, m_shKawaseUpFrag, 1);

    // Pass 5c AgX Tonemap layout (pipeline itself created with swapchain RenderPass)
    mkDsl({
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr}
    }, m_dslTonemap);
    mkPl(m_dslTonemap, VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT, sizeof(TonemapPC), m_plTonemap);

    // Allocate & bind descriptor sets
    auto writeImg = [&](VkDescriptorSet ds, uint32_t binding, VkImageView view, VkSampler samp,
                        VkDescriptorType type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                        VkImageLayout layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        VkDescriptorImageInfo ii{samp, view, layout};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = ds; w.dstBinding = binding; w.descriptorCount = 1; w.descriptorType = type; w.pImageInfo = &ii;
        vk.vkUpdateDescriptorSets(m_device, 1, &w, 0, nullptr);
    };

    m_dsGBuffer = allocDs(m_dslGBuffer);
    writeImg(m_dsGBuffer, 0, m_texBackdropFar.view,  m_nearestSampler);
    writeImg(m_dsGBuffer, 1, m_texWorldLow.view,     m_nearestSampler);
    writeImg(m_dsGBuffer, 2, m_texMaterialMask.view, m_nearestSampler);

    m_dsWater = allocDs(m_dslWater);
    writeImg(m_dsWater, 0, m_gAlbedo0.view,       m_linearSampler);
    writeImg(m_dsWater, 1, m_gNrm0.view,          m_linearSampler);
    writeImg(m_dsWater, 2, m_gEmisMat.view,       m_nearestSampler);
    writeImg(m_dsWater, 3, m_texSprites.view,     m_linearSampler);
    writeImg(m_dsWater, 4, m_texDummyNormal.view, m_linearSampler);

    if (m_supportsGiCompute) {
        for (int p = 0; p < 2; ++p) {
            m_dsJfa[p] = allocDs(m_dslJfa);
            writeImg(m_dsJfa[p], 0, m_gEmisMat.view, m_nearestSampler);
            writeImg(m_dsJfa[p], 1, m_jfaSeed[p].view,     VK_NULL_HANDLE, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_IMAGE_LAYOUT_GENERAL);
            writeImg(m_dsJfa[p], 2, m_jfaSeed[1 - p].view, VK_NULL_HANDLE, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_IMAGE_LAYOUT_GENERAL);
            writeImg(m_dsJfa[p], 3, m_sdfDist.view,        VK_NULL_HANDLE, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_IMAGE_LAYOUT_GENERAL);

            m_dsRc[p] = allocDs(m_dslRc);
            writeImg(m_dsRc[p], 0, m_gEmisMat.view, m_nearestSampler);
            writeImg(m_dsRc[p], 1, m_sdfDist.view,  m_nearestSampler);
            writeImg(m_dsRc[p], 2, m_cascade[1 - p].view, m_linearSampler);
            writeImg(m_dsRc[p], 3, m_cascade[p].view, VK_NULL_HANDLE, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_IMAGE_LAYOUT_GENERAL);
        }
    }

    VkImageView cascade0View = m_supportsGiCompute ? m_cascade[0].view : m_texDummyNormal.view;
    for (uint32_t f = 0; f < kFramesInFlight; ++f) {
        m_dsDeferred[f] = allocDs(m_dslDeferred);
        writeImg(m_dsDeferred[f], 0, m_gAlbedo1.view,      m_linearSampler);
        writeImg(m_dsDeferred[f], 1, m_gNrm1.view,         m_linearSampler);
        writeImg(m_dsDeferred[f], 2, m_gEmisMat.view,      m_nearestSampler);
        writeImg(m_dsDeferred[f], 3, cascade0View,         m_nearestSampler);
        writeImg(m_dsDeferred[f], 4, m_texSprites.view,    m_nearestSampler);
        writeImg(m_dsDeferred[f], 5, m_texForeground.view, m_nearestSampler);
        writeImg(m_dsDeferred[f], 6, m_texEffect.view,     m_linearSampler);
        writeImg(m_dsDeferred[f], 7, m_texHud.view,        m_nearestSampler);

        VkDescriptorBufferInfo bi{m_lightsBuf[f].buffer, 0, m_lightsBuf[f].size};
        VkWriteDescriptorSet wb{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        wb.dstSet = m_dsDeferred[f]; wb.dstBinding = 8; wb.descriptorCount = 1;
        wb.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wb.pBufferInfo = &bi;
        vk.vkUpdateDescriptorSets(m_device, 1, &wb, 0, nullptr);
    }

    m_dsBloomDown[0] = allocDs(m_dslBloom); writeImg(m_dsBloomDown[0], 0, m_hdrColor.view,    m_linearSampler);
    m_dsBloomDown[1] = allocDs(m_dslBloom); writeImg(m_dsBloomDown[1], 0, m_bloomDown[0].view, m_linearSampler);
    m_dsBloomDown[2] = allocDs(m_dslBloom); writeImg(m_dsBloomDown[2], 0, m_bloomDown[1].view, m_linearSampler);
    m_dsBloomUp[0]   = allocDs(m_dslBloom); writeImg(m_dsBloomUp[0],   0, m_bloomDown[2].view, m_linearSampler);
    m_dsBloomUp[1]   = allocDs(m_dslBloom); writeImg(m_dsBloomUp[1],   0, m_bloomUp[0].view,   m_linearSampler);

    m_dsTonemap = allocDs(m_dslTonemap);
    writeImg(m_dsTonemap, 2, m_texWorldLow.view, m_nearestSampler);
    writeImg(m_dsTonemap, 0, m_hdrColor.view,   m_linearSampler);
    writeImg(m_dsTonemap, 1, m_bloomUp[1].view, m_linearSampler);
    writeImg(m_dsTonemap, 3, m_texHud.view, m_nearestSampler);
    writeImg(m_dsTonemap, 4, m_texSprites.view, m_nearestSampler);
    writeImg(m_dsTonemap, 5, m_texForeground.view, m_nearestSampler);

    return true;
}

bool PrismVulkanCompositor::attachWindow(ANativeWindow* window) {
    std::lock_guard<std::mutex> lock(m_renderMutex);
    if (!m_initialized || !window) return false;
    destroySwapchainResources();
    if (m_surface) {
        m_driver.vk().vkDestroySurfaceKHR(m_instance, m_surface, nullptr);
        m_surface = VK_NULL_HANDLE;
    }
    m_window = window;

    VkAndroidSurfaceCreateInfoKHR sci{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
    sci.window = window;
    if (m_driver.vk().vkCreateAndroidSurfaceKHR(m_instance, &sci, nullptr, &m_surface) != VK_SUCCESS) {
        VK_LOGE("vkCreateAndroidSurfaceKHR failed");
        return false;
    }
    return createSwapchainResources();
}

void PrismVulkanCompositor::resize(uint32_t /*width*/, uint32_t /*height*/) {
    std::lock_guard<std::mutex> lock(m_renderMutex);
    m_needResize = true;
}

void PrismVulkanCompositor::detachWindow() {
    std::lock_guard<std::mutex> lock(m_renderMutex);
    if (m_device) m_driver.vk().vkDeviceWaitIdle(m_device);
    destroySwapchainResources();
    if (m_surface) {
        m_driver.vk().vkDestroySurfaceKHR(m_instance, m_surface, nullptr);
        m_surface = VK_NULL_HANDLE;
    }
    m_window = nullptr;
}

bool PrismVulkanCompositor::createSwapchainResources() {
    auto& vk = m_driver.vk();
    if (!m_surface) return false;

    VkSurfaceCapabilitiesKHR caps{};
    if (vk.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_physicalDevice, m_surface, &caps) != VK_SUCCESS) return false;
    if (caps.currentExtent.width == 0 || caps.currentExtent.height == 0) return false;

    uint32_t fmtCount = 0;
    vk.vkGetPhysicalDeviceSurfaceFormatsKHR(m_physicalDevice, m_surface, &fmtCount, nullptr);
    std::vector<VkSurfaceFormatKHR> fmts(fmtCount);
    vk.vkGetPhysicalDeviceSurfaceFormatsKHR(m_physicalDevice, m_surface, &fmtCount, fmts.data());
    VkSurfaceFormatKHR chosen = fmts.empty() ? VkSurfaceFormatKHR{VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR} : fmts[0];
    for (const auto& f : fmts) {
        if (f.format == VK_FORMAT_R8G8B8A8_UNORM) { chosen = f; break; }
    }

    m_swapFormat = chosen.format;
    m_swapExtent = caps.currentExtent;

    uint32_t imgCount = std::max(caps.minImageCount + 1u, 2u);
    if (caps.maxImageCount > 0 && imgCount > caps.maxImageCount) imgCount = caps.maxImageCount;

    VkSwapchainCreateInfoKHR sci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    sci.surface = m_surface;
    sci.minImageCount = imgCount;
    sci.imageFormat = m_swapFormat;
    sci.imageColorSpace = chosen.colorSpace;
    sci.imageExtent = m_swapExtent;
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform = caps.currentTransform;
    sci.compositeAlpha = (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)
        ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    sci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    sci.clipped = VK_TRUE;

    if (vk.vkCreateSwapchainKHR(m_device, &sci, nullptr, &m_swapchain) != VK_SUCCESS) {
        VK_LOGE("vkCreateSwapchainKHR failed");
        return false;
    }

    uint32_t scCount = 0;
    vk.vkGetSwapchainImagesKHR(m_device, m_swapchain, &scCount, nullptr);
    m_swapImages.resize(scCount);
    vk.vkGetSwapchainImagesKHR(m_device, m_swapchain, &scCount, m_swapImages.data());

    m_rpSwapchain = createColorRenderPass({m_swapFormat}, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    m_pipeTonemap = createFullscreenPipeline(m_rpSwapchain, m_plTonemap, m_shTonemapAgxFrag, 1);

    if (m_shHandheldReliefVert) {
        m_pipeHandheldRelief = createFullscreenPipeline(m_rpSwapchain, m_plTonemap, m_shTonemapAgxFrag, 1, m_shHandheldReliefVert);
        if (!m_pipeHandheldRelief) VK_LOGE("Handheld relief pipeline unavailable; using flat Ultra");
    }

    m_swapViews.resize(scCount);
    m_swapFramebuffers.resize(scCount);
    for (uint32_t i = 0; i < scCount; ++i) {
        VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vci.image = m_swapImages[i];
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vci.format = m_swapFormat;
        vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vk.vkCreateImageView(m_device, &vci, nullptr, &m_swapViews[i]);
        m_swapFramebuffers[i] = createFramebuffer(m_rpSwapchain, {m_swapViews[i]}, m_swapExtent.width, m_swapExtent.height);
    }

    m_needResize = false;
    VK_LOGI("Swapchain created: %ux%u (%u images)", m_swapExtent.width, m_swapExtent.height, scCount);
    return true;
}

void PrismVulkanCompositor::destroySwapchainResources() {
    auto& vk = m_driver.vk();
    if (!m_device) return;
    vk.vkDeviceWaitIdle(m_device);
    for (auto fb : m_swapFramebuffers) if (fb) vk.vkDestroyFramebuffer(m_device, fb, nullptr);
    for (auto v  : m_swapViews)        if (v)  vk.vkDestroyImageView(m_device, v, nullptr);
    m_swapFramebuffers.clear();
    m_swapViews.clear();
    m_swapImages.clear();
    if (m_pipeHandheldRelief) { vk.vkDestroyPipeline(m_device, m_pipeHandheldRelief, nullptr); m_pipeHandheldRelief = VK_NULL_HANDLE; }
    if (m_pipeTonemap) { vk.vkDestroyPipeline(m_device, m_pipeTonemap, nullptr); m_pipeTonemap = VK_NULL_HANDLE; }
    if (m_rpSwapchain) { vk.vkDestroyRenderPass(m_device, m_rpSwapchain, nullptr); m_rpSwapchain = VK_NULL_HANDLE; }
    if (m_swapchain)   { vk.vkDestroySwapchainKHR(m_device, m_swapchain, nullptr); m_swapchain = VK_NULL_HANDLE; }
}

void PrismVulkanCompositor::transitionImage(VkCommandBuffer cmd, GpuImage& img, VkImageLayout newLayout,
                                            VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage,
                                            VkAccessFlags srcAccess, VkAccessFlags dstAccess) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.oldLayout = img.layout;
    b.newLayout = newLayout;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img.image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    m_driver.vk().vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
    img.layout = newLayout;
}

void PrismVulkanCompositor::uploadLayerTexture(VkCommandBuffer cmd, GpuImage& img, size_t stagingOffset,
                                               const void* srcData, uint32_t srcW, uint32_t srcH,
                                               uint32_t srcPitch, uint32_t bpp) {
    auto* dst = static_cast<uint8_t*>(m_staging[m_frameIndex].mapped) + stagingOffset;
    const uint32_t dstRowBytes = img.width * bpp;
    if (!srcData || srcW == 0 || srcH == 0) {
        std::memset(dst, 0, static_cast<size_t>(dstRowBytes) * img.height);
    } else {
        const uint32_t copyPx = std::min(srcW, img.width);
        const uint32_t copyW = copyPx * bpp;
        const uint32_t copyH = std::min(srcH, img.height);
        for (uint32_t y = 0; y < img.height; ++y) {
            uint8_t* rowDst = dst + static_cast<size_t>(y) * dstRowBytes;
            if (y < copyH) {
                std::memcpy(rowDst, static_cast<const uint8_t*>(srcData) + static_cast<size_t>(y) * srcPitch, copyW);
                if (copyW < dstRowBytes) {
                    // Duplicate last active pixel into 1 border texel to prevent black bleed during linear bloom
                    if (copyPx > 0) {
                        std::memcpy(rowDst + copyW, rowDst + (copyPx - 1u) * bpp, bpp);
                    }
                    if (copyW + bpp < dstRowBytes) {
                        std::memset(rowDst + copyW + bpp, 0, dstRowBytes - copyW - bpp);
                    }
                }
            } else if (y == copyH && copyH > 0) {
                std::memcpy(rowDst, dst + static_cast<size_t>(copyH - 1u) * dstRowBytes, dstRowBytes);
            } else {
                std::memset(rowDst, 0, dstRowBytes);
            }
        }
    }

    transitionImage(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_ACCESS_TRANSFER_WRITE_BIT);

    VkBufferImageCopy region{};
    region.bufferOffset = stagingOffset;
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {img.width, img.height, 1};
    m_driver.vk().vkCmdCopyBufferToImage(cmd, m_staging[m_frameIndex].buffer, img.image,
                                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    transitionImage(cmd, img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
}

bool PrismVulkanCompositor::renderLayeredFrame(const LayeredVideoFrame& scene) {
    std::lock_guard<std::mutex> lock(m_renderMutex);
    if (!m_initialized || !m_swapchain) return false;

    auto& vk = m_driver.vk();
    if (m_needResize) {
        destroySwapchainResources();
        if (!createSwapchainResources()) return false;
    }

    const uint32_t f = m_frameIndex;
    vk.vkWaitForFences(m_device, 1, &m_inFlight[f], VK_TRUE, UINT64_MAX);

    uint32_t swapIdx = 0;
    VkResult acq = vk.vkAcquireNextImageKHR(m_device, m_swapchain, UINT64_MAX, m_imgAvail[f], VK_NULL_HANDLE, &swapIdx);
    if (acq == VK_ERROR_OUT_OF_DATE_KHR) {
        m_needResize = true;
        return false;
    }
    if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) return false;

    vk.vkResetFences(m_device, 1, &m_inFlight[f]);
    VkCommandBuffer cmd = m_cmdBufs[f];
    vk.vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vk.vkBeginCommandBuffer(cmd, &bi);

    // Match incoming Z-priority layers
    const RenderLayer* lFar = nullptr;
    const RenderLayer* lMain = nullptr;
    const RenderLayer* lSpr = nullptr;
    const RenderLayer* lFg = nullptr;
    const RenderLayer* lFx = nullptr;
    const RenderLayer* lHud = nullptr;
    for (uint32_t i = 0; i < scene.layerCount; ++i) {
        const auto& l = scene.layers[i];
        switch (l.kind) {
            case LayerKind::BackgroundFar:  lFar  = &l; break;
            case LayerKind::BackgroundMain: lMain = &l; break;
            case LayerKind::Sprites:        lSpr  = &l; break;
            case LayerKind::Foreground:     lFg   = &l; break;
            case LayerKind::Effect:         lFx   = &l; break;
            case LayerKind::Hud:            lHud  = &l; break;
        }
    }

    const size_t rgbaBytes = static_cast<size_t>(kCanvasW) * kCanvasH * 4u;
    size_t off = 0;
    auto upRgba = [&](GpuImage& img, const RenderLayer* l) {
        uploadLayerTexture(cmd, img, off,
                           l ? l->colorBuffer.data : nullptr,
                           l ? l->colorBuffer.width : 0,
                           l ? l->colorBuffer.height : 0,
                           l ? l->colorBuffer.pitch : 0, 4u);
        off += rgbaBytes;
    };
    upRgba(m_texBackdropFar, lFar);
    upRgba(m_texWorldLow,    lMain);
    upRgba(m_texSprites,     lSpr);
    upRgba(m_texForeground,  lFg);
    upRgba(m_texEffect,      lFx);
    upRgba(m_texHud,         lHud);

    uploadLayerTexture(cmd, m_texMaterialMask, off,
                       lMain ? lMain->materialMask : nullptr,
                       lMain ? lMain->colorBuffer.width : 0,
                       lMain ? lMain->colorBuffer.height : 0,
                       lMain ? lMain->materialMaskPitch : 0, 1u);

    if (m_texDummyNormal.layout == VK_IMAGE_LAYOUT_UNDEFINED) {
        transitionImage(cmd, m_texDummyNormal, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                        0, VK_ACCESS_SHADER_READ_BIT);
    }

    // Upload PointLight2D SSBO
    uint32_t lightCount = std::min(scene.lightCount, kMaxLights);
    auto* gpuLights = static_cast<GpuPointLight*>(m_lightsBuf[f].mapped);
    for (uint32_t i = 0; i < lightCount; ++i) {
        const auto& src = scene.lights[i];
        gpuLights[i].posRadiusIntensity[0] = src.x;
        gpuLights[i].posRadiusIntensity[1] = src.y;
        gpuLights[i].posRadiusIntensity[2] = src.radius;
        gpuLights[i].posRadiusIntensity[3] = src.intensity;
        gpuLights[i].colorFlags[0] = src.r;
        gpuLights[i].colorFlags[1] = src.g;
        gpuLights[i].colorFlags[2] = src.b;
        gpuLights[i].colorFlags[3] = src.castShadows ? 1.0f : 0.0f;
    }

    const uint32_t presetVal = m_settings.presetMode.load(std::memory_order_relaxed);
    const bool isPure        = (presetVal == static_cast<uint32_t>(PrismPreset::Pure));
    const bool isUltra       = (presetVal == static_cast<uint32_t>(PrismPreset::Ultra));
    const bool pbrOn         = !isPure && m_settings.enablePbrNormals.load(std::memory_order_relaxed);
    const bool giOn          = !isPure && m_supportsGiCompute && m_settings.enableRadianceGi.load(std::memory_order_relaxed);
    const bool waterOn       = !isPure && m_settings.enableWaterSsr.load(std::memory_order_relaxed);
    const bool dualScreen    = m_settings.dualScreenActive.load(std::memory_order_relaxed);
    const bool zelda2Pixels = isUltra && m_settings.nativeZelda2Session.load(std::memory_order_relaxed);
    if (zelda2Pixels) {
        // Ignore the old full-screen Link halo. Derive compact light positions
        // from the actual captured torch/fire layer, not RGB guesswork.
        std::array<Zelda2FireLight, kMaxLights> fires{};
        lightCount = lMain ? findZelda2FireLights(lMain->materialMask,
            std::min(lMain->colorBuffer.width,kCanvasW),
            std::min(lMain->colorBuffer.height,kCanvasH), lMain->materialMaskPitch, fires) : 0u;
        for(uint32_t i=0;i<lightCount;++i) {
            const auto& light=fires[i];
            gpuLights[i].posRadiusIntensity[0]=light.x; gpuLights[i].posRadiusIntensity[1]=light.y;
            gpuLights[i].posRadiusIntensity[2]=42.0f; gpuLights[i].posRadiusIntensity[3]=0.58f;
            gpuLights[i].colorFlags[0]=1.0f; gpuLights[i].colorFlags[1]=0.83f;
            gpuLights[i].colorFlags[2]=0.61f; gpuLights[i].colorFlags[3]=1.0f;
        }
    }


    auto runFsPass = [&](VkRenderPass rp, VkFramebuffer fb, uint32_t w, uint32_t h,
                         VkPipeline pipe, VkPipelineLayout pl, VkDescriptorSet ds,
                         const void* pcData, uint32_t pcSize, uint32_t vertices = 3) {
        VkRenderPassBeginInfo rpbi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rpbi.renderPass = rp;
        rpbi.framebuffer = fb;
        rpbi.renderArea = {{0, 0}, {w, h}};
        VkClearValue black{}; black.color.float32[3]=1.0f;
        const bool present=rp==m_rpSwapchain;
        if(present){rpbi.clearValueCount=1;rpbi.pClearValues=&black;}
        vk.vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp{0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h), 0.0f, 1.0f};
        VkRect2D sc{{0, 0}, {w, h}};
        // Native handheld aspect wins even while the Android Surface is between
        // layouts/resizes. Never stretch/crop a 240x160 or 284x160 view.
        if(present && m_settings.handheldSession.load(std::memory_order_relaxed)
           && scene.canvasWidth && scene.canvasHeight) {
            uint32_t fitW=w,fitH=h;
            if(uint64_t(w)*scene.canvasHeight>uint64_t(h)*scene.canvasWidth)
                fitW=std::max(1u,static_cast<uint32_t>((uint64_t(h)*scene.canvasWidth)/scene.canvasHeight));
            else
                fitH=std::max(1u,static_cast<uint32_t>((uint64_t(w)*scene.canvasHeight)/scene.canvasWidth));
            const int32_t x=static_cast<int32_t>((w-fitW)/2), y=static_cast<int32_t>((h-fitH)/2);
            vp={float(x),float(y),float(fitW),float(fitH),0.0f,1.0f};
            sc={{x,y},{fitW,fitH}};
        }
        vk.vkCmdSetViewport(cmd, 0, 1, &vp);
        vk.vkCmdSetScissor(cmd, 0, 1, &sc);
        vk.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        vk.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, 0, 1, &ds, 0, nullptr);
        VkShaderStageFlags stages = VK_SHADER_STAGE_FRAGMENT_BIT;
        if (pl == m_plTonemap) stages |= VK_SHADER_STAGE_VERTEX_BIT;
        vk.vkCmdPushConstants(cmd, pl, stages, 0, pcSize, pcData);
        vk.vkCmdDraw(cmd, vertices, 1, 0, 0);
        vk.vkCmdEndRenderPass(cmd);
    };

    // PASS 1: G-Buffer + Auto Sobel Normals
    BaseGBufferPC gbPc{1.0f / kCanvasW, 1.0f / kCanvasH, zelda2Pixels ? 0.60f : (isUltra ? 2.4f : 1.7f), zelda2Pixels ? -1.0f : (isUltra ? 2.1f : 1.4f)};
    runFsPass(m_rpGBuffer, m_fbGBuffer, kCanvasW, kCanvasH, m_pipeGBuffer, m_plGBuffer, m_dsGBuffer, &gbPc, sizeof(gbPc));
    m_gAlbedo0.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    m_gNrm0.layout    = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    m_gEmisMat.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    // PASS 2: Feedback-Loop-Free Water / Ice Reflections
    m_elapsedSec += 1.0f / 60.0f;
    WaterPC wPc{
        lMain ? lMain->scrollX : 0.0f, lMain ? lMain->scrollY : 0.0f,
        static_cast<float>(kCanvasW), static_cast<float>(kCanvasH),
        m_elapsedSec, 48.0f, 0.022f, isUltra ? 0.38f : 0.24f,
        waterOn && !zelda2Pixels ? 1u : 0u, 1u
    };
    runFsPass(m_rpWater, m_fbWater, kCanvasW, kCanvasH, m_pipeWater, m_plWater, m_dsWater, &wPc, sizeof(wPc));
    m_gAlbedo1.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    m_gNrm1.layout    = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    // PASS 3: 2D JFA SDF + 2D Radiance Cascades Compute GI
    if (giOn) {
        transitionImage(cmd, m_jfaSeed[0], VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, VK_ACCESS_SHADER_WRITE_BIT);
        transitionImage(cmd, m_jfaSeed[1], VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, VK_ACCESS_SHADER_WRITE_BIT);
        transitionImage(cmd, m_sdfDist,    VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, VK_ACCESS_SHADER_WRITE_BIT);

        const uint32_t jfaGx = (kCanvasW + 7u) / 8u;
        const uint32_t jfaGy = (kCanvasH + 7u) / 8u;
        vk.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeJfa);

        // Stage 0: Seed -> writes jfaSeed[1] (dsJfa[0])
        JfaPC jPc{kCanvasW, kCanvasH, 0u, 0};
        vk.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_plJfa, 0, 1, &m_dsJfa[0], 0, nullptr);
        vk.vkCmdPushConstants(cmd, m_plJfa, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(jPc), &jPc);
        vk.vkCmdDispatch(cmd, jfaGx, jfaGy, 1);

        int readSlot = 1;
        for (int step = 256; step >= 1; step >>= 1) {
            transitionImage(cmd, m_jfaSeed[readSlot], VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
            jPc.stage = 1u; jPc.stepSize = step;
            vk.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_plJfa, 0, 1, &m_dsJfa[readSlot], 0, nullptr);
            vk.vkCmdPushConstants(cmd, m_plJfa, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(jPc), &jPc);
            vk.vkCmdDispatch(cmd, jfaGx, jfaGy, 1);
            readSlot = 1 - readSlot;
        }
        // Stage 2: Resolve SDF
        transitionImage(cmd, m_jfaSeed[readSlot], VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
        jPc.stage = 2u; jPc.stepSize = 0;
        vk.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_plJfa, 0, 1, &m_dsJfa[readSlot], 0, nullptr);
        vk.vkCmdPushConstants(cmd, m_plJfa, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(jPc), &jPc);
        vk.vkCmdDispatch(cmd, jfaGx, jfaGy, 1);

        transitionImage(cmd, m_sdfDist, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);

        // Radiance Cascades top-down: C3 -> c[1], C2 -> c[0], C1 -> c[1], C0 -> c[0]
        vk.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeRc);
        const uint32_t rcGx = (kCascadeW + 7u) / 8u;
        const uint32_t rcGy = (kCascadeH + 7u) / 8u;
        for (int cIdx = static_cast<int>(kCascadeCount) - 1; cIdx >= 0; --cIdx) {
            const int dstSlot = cIdx & 1;
            const int srcSlot = 1 - dstSlot;
            if (m_cascade[srcSlot].layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
                transitionImage(cmd, m_cascade[srcSlot], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
            }
            transitionImage(cmd, m_cascade[dstSlot], VK_IMAGE_LAYOUT_GENERAL,
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, VK_ACCESS_SHADER_WRITE_BIT);

            CascadePC rcPc{
                kCascadeW, kCascadeH,
                static_cast<float>(kCanvasW), static_cast<float>(kCanvasH),
                scene.ambientR, scene.ambientG, scene.ambientB, scene.ambientIntensity,
                static_cast<uint32_t>(cIdx), kCascadeCount, 3.0f
            };
            vk.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_plRc, 0, 1, &m_dsRc[dstSlot], 0, nullptr);
            vk.vkCmdPushConstants(cmd, m_plRc, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(rcPc), &rcPc);
            vk.vkCmdDispatch(cmd, rcGx, rcGy, 1);
        }
        transitionImage(cmd, m_cascade[0], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                        VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    } else if (m_supportsGiCompute && m_cascade[0].layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        transitionImage(cmd, m_cascade[0], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, VK_ACCESS_SHADER_READ_BIT);
    }

    // PASS 4: Deferred PBR + Sprite PixelRamp Relief & Drop Shadow + Canopy + ColorMath + HUD
    uint32_t defFlags = 0u;
    if (dualScreen) defFlags |= kFlagDualScreen;
    if (pbrOn)      defFlags |= kFlagPbrNormal;
    if (giOn)       defFlags |= kFlagRadianceGi;
    if (m_settings.handheldSession.load() && scene.layerCount==6) defFlags |= 64u;
    if (zelda2Pixels) defFlags |= kFlagZelda2Pixels;
    if (lFx) {
        if (lFx->blendMode == LayerBlendMode::Additive)        defFlags |= kFlagFxAdditive;
        if (lFx->blendMode == LayerBlendMode::SubtractiveHalf) defFlags |= kFlagFxSubHalf;
    }

    DeferredPC defPc{
        static_cast<float>(kCanvasW), static_cast<float>(kCanvasH),
        kCascadeW, kCascadeH, lightCount, defFlags,
        zelda2Pixels ? 0.70f : (isUltra ? 1.32f : 1.08f), zelda2Pixels ? 42.0f : 28.0f,
        zelda2Pixels ? 0.65f : (isUltra ? 2.6f : 1.6f), zelda2Pixels ? 0.13f : (isUltra ? 0.42f : 0.28f)
    };
    runFsPass(m_rpHdrSingle, m_fbDeferred, kCanvasW, kCanvasH, m_pipeDeferred, m_plDeferred, m_dsDeferred[f], &defPc, sizeof(defPc));

    // PASS 5a/5b: Dual Kawase Bloom
    for (int i = 0; i < 3; ++i) {
        const uint32_t srcW = (i == 0) ? kCanvasW : m_bloomDown[i - 1].width;
        const uint32_t srcH = (i == 0) ? kCanvasH : m_bloomDown[i - 1].height;
        KawaseDownPC kd{1.0f / srcW, 1.0f / srcH, 1.0f, 0.90f, 0.45f, i == 0 ? 1u : 0u};
        runFsPass(m_rpHdrSingle, m_fbBloomDown[i], m_bloomDown[i].width, m_bloomDown[i].height,
                  m_pipeBloomDown, m_plBloomDown, m_dsBloomDown[i], &kd, sizeof(kd));
    }
    for (int i = 0; i < 2; ++i) {
        const uint32_t srcW = (i == 0) ? m_bloomDown[2].width : m_bloomUp[0].width;
        const uint32_t srcH = (i == 0) ? m_bloomDown[2].height : m_bloomUp[0].height;
        KawaseUpPC ku{1.0f / srcW, 1.0f / srcH, 1.15f, 0.0f};
        runFsPass(m_rpHdrSingle, m_fbBloomUp[i], m_bloomUp[i].width, m_bloomUp[i].height,
                  m_pipeBloomUp, m_plBloomUp, m_dsBloomUp[i], &ku, sizeof(ku));
    }

    // PASS 5c: AgX Tonemap + Dynamic Canvas UV Crop + Swapchain Present
    const uint32_t activeW = std::clamp(scene.canvasWidth ? scene.canvasWidth : 426u, 64u, kCanvasW);
    const uint32_t activeH = std::clamp(scene.canvasHeight ? scene.canvasHeight : 240u, 64u, kCanvasH);
    TonemapPC tmPc{
        1.0f,
        zelda2Pixels ? 0.025f : (isUltra ? 0.36f : 0.22f),
        isUltra ? 1.18f : 1.08f,
        presetVal,
        static_cast<float>(activeW) / static_cast<float>(kCanvasW),
        static_cast<float>(activeH) / static_cast<float>(kCanvasH),
        zelda2Pixels ? (1u | (dualScreen ? 2u : 0u)) : (defFlags & 64u)
    };
    const bool relief = isUltra && m_pipeHandheldRelief && m_settings.handheldSession.load(std::memory_order_relaxed);
    runFsPass(m_rpSwapchain, m_swapFramebuffers[swapIdx], m_swapExtent.width, m_swapExtent.height,
              relief ? m_pipeHandheldRelief : m_pipeTonemap, m_plTonemap, m_dsTonemap, &tmPc, sizeof(tmPc),
              relief ? 96u * 64u * 6u : 3u);

    vk.vkEndCommandBuffer(cmd);

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.waitSemaphoreCount = 1;
    si.pWaitSemaphores = &m_imgAvail[f];
    si.pWaitDstStageMask = &waitStage;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &m_renderDone[f];
    vk.vkQueueSubmit(m_queue, 1, &si, m_inFlight[f]);

    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &m_renderDone[f];
    pi.swapchainCount = 1;
    pi.pSwapchains = &m_swapchain;
    pi.pImageIndices = &swapIdx;
    VkResult pres = vk.vkQueuePresentKHR(m_queue, &pi);
    if (pres == VK_ERROR_OUT_OF_DATE_KHR || pres == VK_SUBOPTIMAL_KHR) {
        m_needResize = true;
    }

    m_frameIndex = (m_frameIndex + 1u) % kFramesInFlight;
    return true;
}

std::string PrismVulkanCompositor::activeDriverAndGpuLabel() const {
    return m_driver.activeDriverLabel() + " • " + m_gpuName;
}

void PrismVulkanCompositor::shutdown() {
    std::lock_guard<std::mutex> lock(m_renderMutex);
    if (!m_initialized) return;

    auto& vk = m_driver.vk();
    if (m_device) vk.vkDeviceWaitIdle(m_device);
    destroySwapchainResources();
    if (m_surface) { vk.vkDestroySurfaceKHR(m_instance, m_surface, nullptr); m_surface = VK_NULL_HANDLE; }

    auto destroyPipe = [&](VkPipeline& p) { if (p) { vk.vkDestroyPipeline(m_device, p, nullptr); p = VK_NULL_HANDLE; } };
    auto destroyPl   = [&](VkPipelineLayout& l) { if (l) { vk.vkDestroyPipelineLayout(m_device, l, nullptr); l = VK_NULL_HANDLE; } };
    auto destroyDsl  = [&](VkDescriptorSetLayout& d) { if (d) { vk.vkDestroyDescriptorSetLayout(m_device, d, nullptr); d = VK_NULL_HANDLE; } };
    auto destroyFb   = [&](VkFramebuffer& fb) { if (fb) { vk.vkDestroyFramebuffer(m_device, fb, nullptr); fb = VK_NULL_HANDLE; } };
    auto destroyRp   = [&](VkRenderPass& rp) { if (rp) { vk.vkDestroyRenderPass(m_device, rp, nullptr); rp = VK_NULL_HANDLE; } };
    auto destroySh   = [&](VkShaderModule& m) { if (m) { vk.vkDestroyShaderModule(m_device, m, nullptr); m = VK_NULL_HANDLE; } };

    destroyPipe(m_pipeGBuffer); destroyPipe(m_pipeWater); destroyPipe(m_pipeJfa); destroyPipe(m_pipeRc);
    destroyPipe(m_pipeDeferred); destroyPipe(m_pipeBloomDown); destroyPipe(m_pipeBloomUp);
    destroyPl(m_plGBuffer); destroyPl(m_plWater); destroyPl(m_plJfa); destroyPl(m_plRc);
    destroyPl(m_plDeferred); destroyPl(m_plBloomDown); destroyPl(m_plBloomUp); destroyPl(m_plTonemap);
    destroyDsl(m_dslGBuffer); destroyDsl(m_dslWater); destroyDsl(m_dslJfa); destroyDsl(m_dslRc);
    destroyDsl(m_dslDeferred); destroyDsl(m_dslBloom); destroyDsl(m_dslTonemap);
    destroyFb(m_fbGBuffer); destroyFb(m_fbWater); destroyFb(m_fbDeferred);
    for (int i = 0; i < 3; ++i) destroyFb(m_fbBloomDown[i]);
    for (int i = 0; i < 2; ++i) destroyFb(m_fbBloomUp[i]);
    destroyRp(m_rpGBuffer); destroyRp(m_rpWater); destroyRp(m_rpHdrSingle);

    if (m_descPool) { vk.vkDestroyDescriptorPool(m_device, m_descPool, nullptr); m_descPool = VK_NULL_HANDLE; }

    destroySh(m_shFullscreenVert); destroySh(m_shGBufferBaseFrag); destroySh(m_shPbrTileVert);
    destroySh(m_shPbrTileFrag); destroySh(m_shWaterFrag); destroySh(m_shJfaComp);
    destroySh(m_shRadianceComp); destroySh(m_shDeferredPbrFrag); destroySh(m_shKawaseDownFrag);
    destroySh(m_shKawaseUpFrag); destroySh(m_shTonemapAgxFrag); destroySh(m_shHandheldReliefVert);

    destroyImage(m_texBackdropFar); destroyImage(m_texWorldLow); destroyImage(m_texSprites);
    destroyImage(m_texForeground); destroyImage(m_texEffect); destroyImage(m_texHud);
    destroyImage(m_texMaterialMask); destroyImage(m_texDummyNormal);
    destroyImage(m_gAlbedo0); destroyImage(m_gNrm0); destroyImage(m_gEmisMat);
    destroyImage(m_gAlbedo1); destroyImage(m_gNrm1); destroyImage(m_hdrColor);
    for (int i = 0; i < 3; ++i) destroyImage(m_bloomDown[i]);
    for (int i = 0; i < 2; ++i) destroyImage(m_bloomUp[i]);
    destroyImage(m_jfaSeed[0]); destroyImage(m_jfaSeed[1]); destroyImage(m_sdfDist);
    destroyImage(m_cascade[0]); destroyImage(m_cascade[1]);

    for (uint32_t i = 0; i < kFramesInFlight; ++i) {
        destroyBuffer(m_staging[i]);
        destroyBuffer(m_lightsBuf[i]);
        if (m_imgAvail[i])   vk.vkDestroySemaphore(m_device, m_imgAvail[i], nullptr);
        if (m_renderDone[i]) vk.vkDestroySemaphore(m_device, m_renderDone[i], nullptr);
        if (m_inFlight[i])   vk.vkDestroyFence(m_device, m_inFlight[i], nullptr);
    }

    if (m_nearestSampler) vk.vkDestroySampler(m_device, m_nearestSampler, nullptr);
    if (m_linearSampler)  vk.vkDestroySampler(m_device, m_linearSampler, nullptr);
    if (m_cmdPool)        vk.vkDestroyCommandPool(m_device, m_cmdPool, nullptr);
    if (m_device)         vk.vkDestroyDevice(m_device, nullptr);
    if (m_instance)       vk.vkDestroyInstance(m_instance, nullptr);

    m_driver.shutdown();
    m_device = VK_NULL_HANDLE;
    m_instance = VK_NULL_HANDLE;
    m_initialized = false;
}

} // namespace bitprism::render
