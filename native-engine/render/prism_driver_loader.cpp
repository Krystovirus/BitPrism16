#include "prism_driver_loader.h"

#include <android/log.h>
#include <dlfcn.h>

#define DRV_LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "PrismDriver", __VA_ARGS__)
#define DRV_LOGW(...) __android_log_print(ANDROID_LOG_WARN,  "PrismDriver", __VA_ARGS__)
#define DRV_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "PrismDriver", __VA_ARGS__)

namespace bitprism::render {

namespace {
template <typename T>
bool loadSymInstance(const VkDispatch& vk, VkInstance inst, const char* name, T& outFn) {
    outFn = reinterpret_cast<T>(vk.vkGetInstanceProcAddr(inst, name));
    if (!outFn) {
        DRV_LOGE("Missing Vulkan instance symbol: %s", name);
        return false;
    }
    return true;
}

template <typename T>
bool loadSymDevice(const VkDispatch& vk, VkDevice dev, const char* name, T& outFn) {
    outFn = reinterpret_cast<T>(vk.vkGetDeviceProcAddr(dev, name));
    if (!outFn) {
        DRV_LOGE("Missing Vulkan device symbol: %s", name);
        return false;
    }
    return true;
}
} // namespace

PrismDriverLoader::~PrismDriverLoader() {
    shutdown();
}

bool PrismDriverLoader::initialize(const CustomDriverConfig& config) {
    shutdown();

    if (config.useCustomDriver && !config.customDriverDir.empty() && !config.customDriverName.empty()) {
        std::string fullPath = config.customDriverDir;
        if (!fullPath.empty() && fullPath.back() != '/') fullPath.push_back('/');
        fullPath += config.customDriverName;

        // Direct custom Turnip .so probe (when libadrenotools submodule is enabled, swap to adrenotools_open_libvulkan)
        void* customHandle = ::dlopen(fullPath.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (customHandle) {
            auto gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(::dlsym(customHandle, "vkGetInstanceProcAddr"));
            if (gipa) {
                m_libVulkanHandle = customHandle;
                m_vk.vkGetInstanceProcAddr = gipa;
                m_customActive = true;
                m_activeLabel = "Custom Turnip (" + config.customDriverName + ")";
                DRV_LOGI("Loaded custom Vulkan driver: %s", fullPath.c_str());
            } else {
                DRV_LOGW("Custom driver %s missing vkGetInstanceProcAddr, falling back to system Vulkan", fullPath.c_str());
                ::dlclose(customHandle);
            }
        } else {
            DRV_LOGW("Could not dlopen custom driver %s (%s), falling back to system Vulkan",
                     fullPath.c_str(), ::dlerror());
        }
    }

    if (!m_libVulkanHandle) {
        m_libVulkanHandle = ::dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
        if (!m_libVulkanHandle) {
            m_libVulkanHandle = ::dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
        }
        if (!m_libVulkanHandle) {
            DRV_LOGE("Failed to dlopen system libvulkan.so: %s", ::dlerror());
            return false;
        }
        m_vk.vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
            ::dlsym(m_libVulkanHandle, "vkGetInstanceProcAddr"));
        if (!m_vk.vkGetInstanceProcAddr) {
            DRV_LOGE("System libvulkan.so missing vkGetInstanceProcAddr");
            shutdown();
            return false;
        }
        m_customActive = false;
        m_activeLabel = "System Vulkan";
    }

    m_vk.vkCreateInstance = reinterpret_cast<PFN_vkCreateInstance>(
        m_vk.vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkCreateInstance"));
    m_vk.vkEnumerateInstanceExtensionProperties = reinterpret_cast<PFN_vkEnumerateInstanceExtensionProperties>(
        m_vk.vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkEnumerateInstanceExtensionProperties"));

    if (!m_vk.vkCreateInstance) {
        DRV_LOGE("Failed to resolve vkCreateInstance");
        shutdown();
        return false;
    }

    DRV_LOGI("PrismDriver initialized: %s", m_activeLabel.c_str());
    return true;
}

bool PrismDriverLoader::loadInstanceFunctions(VkInstance instance) {
    bool ok = true;
    ok &= loadSymInstance(m_vk, instance, "vkDestroyInstance", m_vk.vkDestroyInstance);
    ok &= loadSymInstance(m_vk, instance, "vkEnumeratePhysicalDevices", m_vk.vkEnumeratePhysicalDevices);
    ok &= loadSymInstance(m_vk, instance, "vkGetPhysicalDeviceProperties", m_vk.vkGetPhysicalDeviceProperties);
    ok &= loadSymInstance(m_vk, instance, "vkGetPhysicalDeviceFeatures", m_vk.vkGetPhysicalDeviceFeatures);
    ok &= loadSymInstance(m_vk, instance, "vkGetPhysicalDeviceFormatProperties", m_vk.vkGetPhysicalDeviceFormatProperties);
    ok &= loadSymInstance(m_vk, instance, "vkGetPhysicalDeviceMemoryProperties", m_vk.vkGetPhysicalDeviceMemoryProperties);
    ok &= loadSymInstance(m_vk, instance, "vkGetPhysicalDeviceQueueFamilyProperties", m_vk.vkGetPhysicalDeviceQueueFamilyProperties);
    ok &= loadSymInstance(m_vk, instance, "vkCreateDevice", m_vk.vkCreateDevice);
    ok &= loadSymInstance(m_vk, instance, "vkGetDeviceProcAddr", m_vk.vkGetDeviceProcAddr);
    ok &= loadSymInstance(m_vk, instance, "vkCreateAndroidSurfaceKHR", m_vk.vkCreateAndroidSurfaceKHR);
    ok &= loadSymInstance(m_vk, instance, "vkDestroySurfaceKHR", m_vk.vkDestroySurfaceKHR);
    ok &= loadSymInstance(m_vk, instance, "vkGetPhysicalDeviceSurfaceSupportKHR", m_vk.vkGetPhysicalDeviceSurfaceSupportKHR);
    ok &= loadSymInstance(m_vk, instance, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR", m_vk.vkGetPhysicalDeviceSurfaceCapabilitiesKHR);
    ok &= loadSymInstance(m_vk, instance, "vkGetPhysicalDeviceSurfaceFormatsKHR", m_vk.vkGetPhysicalDeviceSurfaceFormatsKHR);
    ok &= loadSymInstance(m_vk, instance, "vkGetPhysicalDeviceSurfacePresentModesKHR", m_vk.vkGetPhysicalDeviceSurfacePresentModesKHR);
    return ok;
}

bool PrismDriverLoader::loadDeviceFunctions(VkDevice device) {
    bool ok = true;
    ok &= loadSymDevice(m_vk, device, "vkDestroyDevice", m_vk.vkDestroyDevice);
    ok &= loadSymDevice(m_vk, device, "vkGetDeviceQueue", m_vk.vkGetDeviceQueue);
    ok &= loadSymDevice(m_vk, device, "vkDeviceWaitIdle", m_vk.vkDeviceWaitIdle);
    ok &= loadSymDevice(m_vk, device, "vkCreateSwapchainKHR", m_vk.vkCreateSwapchainKHR);
    ok &= loadSymDevice(m_vk, device, "vkDestroySwapchainKHR", m_vk.vkDestroySwapchainKHR);
    ok &= loadSymDevice(m_vk, device, "vkGetSwapchainImagesKHR", m_vk.vkGetSwapchainImagesKHR);
    ok &= loadSymDevice(m_vk, device, "vkAcquireNextImageKHR", m_vk.vkAcquireNextImageKHR);
    ok &= loadSymDevice(m_vk, device, "vkQueuePresentKHR", m_vk.vkQueuePresentKHR);
    ok &= loadSymDevice(m_vk, device, "vkCreateImage", m_vk.vkCreateImage);
    ok &= loadSymDevice(m_vk, device, "vkDestroyImage", m_vk.vkDestroyImage);
    ok &= loadSymDevice(m_vk, device, "vkGetImageMemoryRequirements", m_vk.vkGetImageMemoryRequirements);
    ok &= loadSymDevice(m_vk, device, "vkBindImageMemory", m_vk.vkBindImageMemory);
    ok &= loadSymDevice(m_vk, device, "vkCreateImageView", m_vk.vkCreateImageView);
    ok &= loadSymDevice(m_vk, device, "vkDestroyImageView", m_vk.vkDestroyImageView);
    ok &= loadSymDevice(m_vk, device, "vkCreateSampler", m_vk.vkCreateSampler);
    ok &= loadSymDevice(m_vk, device, "vkDestroySampler", m_vk.vkDestroySampler);
    ok &= loadSymDevice(m_vk, device, "vkCreateBuffer", m_vk.vkCreateBuffer);
    ok &= loadSymDevice(m_vk, device, "vkDestroyBuffer", m_vk.vkDestroyBuffer);
    ok &= loadSymDevice(m_vk, device, "vkGetBufferMemoryRequirements", m_vk.vkGetBufferMemoryRequirements);
    ok &= loadSymDevice(m_vk, device, "vkBindBufferMemory", m_vk.vkBindBufferMemory);
    ok &= loadSymDevice(m_vk, device, "vkAllocateMemory", m_vk.vkAllocateMemory);
    ok &= loadSymDevice(m_vk, device, "vkFreeMemory", m_vk.vkFreeMemory);
    ok &= loadSymDevice(m_vk, device, "vkMapMemory", m_vk.vkMapMemory);
    ok &= loadSymDevice(m_vk, device, "vkUnmapMemory", m_vk.vkUnmapMemory);
    ok &= loadSymDevice(m_vk, device, "vkCreateRenderPass", m_vk.vkCreateRenderPass);
    ok &= loadSymDevice(m_vk, device, "vkDestroyRenderPass", m_vk.vkDestroyRenderPass);
    ok &= loadSymDevice(m_vk, device, "vkCreateFramebuffer", m_vk.vkCreateFramebuffer);
    ok &= loadSymDevice(m_vk, device, "vkDestroyFramebuffer", m_vk.vkDestroyFramebuffer);
    ok &= loadSymDevice(m_vk, device, "vkCreateShaderModule", m_vk.vkCreateShaderModule);
    ok &= loadSymDevice(m_vk, device, "vkDestroyShaderModule", m_vk.vkDestroyShaderModule);
    ok &= loadSymDevice(m_vk, device, "vkCreateDescriptorSetLayout", m_vk.vkCreateDescriptorSetLayout);
    ok &= loadSymDevice(m_vk, device, "vkDestroyDescriptorSetLayout", m_vk.vkDestroyDescriptorSetLayout);
    ok &= loadSymDevice(m_vk, device, "vkCreateDescriptorPool", m_vk.vkCreateDescriptorPool);
    ok &= loadSymDevice(m_vk, device, "vkDestroyDescriptorPool", m_vk.vkDestroyDescriptorPool);
    ok &= loadSymDevice(m_vk, device, "vkAllocateDescriptorSets", m_vk.vkAllocateDescriptorSets);
    ok &= loadSymDevice(m_vk, device, "vkUpdateDescriptorSets", m_vk.vkUpdateDescriptorSets);
    ok &= loadSymDevice(m_vk, device, "vkCreatePipelineLayout", m_vk.vkCreatePipelineLayout);
    ok &= loadSymDevice(m_vk, device, "vkDestroyPipelineLayout", m_vk.vkDestroyPipelineLayout);
    ok &= loadSymDevice(m_vk, device, "vkCreateGraphicsPipelines", m_vk.vkCreateGraphicsPipelines);
    ok &= loadSymDevice(m_vk, device, "vkCreateComputePipelines", m_vk.vkCreateComputePipelines);
    ok &= loadSymDevice(m_vk, device, "vkDestroyPipeline", m_vk.vkDestroyPipeline);
    ok &= loadSymDevice(m_vk, device, "vkCreateCommandPool", m_vk.vkCreateCommandPool);
    ok &= loadSymDevice(m_vk, device, "vkDestroyCommandPool", m_vk.vkDestroyCommandPool);
    ok &= loadSymDevice(m_vk, device, "vkAllocateCommandBuffers", m_vk.vkAllocateCommandBuffers);
    ok &= loadSymDevice(m_vk, device, "vkBeginCommandBuffer", m_vk.vkBeginCommandBuffer);
    ok &= loadSymDevice(m_vk, device, "vkEndCommandBuffer", m_vk.vkEndCommandBuffer);
    ok &= loadSymDevice(m_vk, device, "vkResetCommandBuffer", m_vk.vkResetCommandBuffer);
    ok &= loadSymDevice(m_vk, device, "vkCreateSemaphore", m_vk.vkCreateSemaphore);
    ok &= loadSymDevice(m_vk, device, "vkDestroySemaphore", m_vk.vkDestroySemaphore);
    ok &= loadSymDevice(m_vk, device, "vkCreateFence", m_vk.vkCreateFence);
    ok &= loadSymDevice(m_vk, device, "vkDestroyFence", m_vk.vkDestroyFence);
    ok &= loadSymDevice(m_vk, device, "vkWaitForFences", m_vk.vkWaitForFences);
    ok &= loadSymDevice(m_vk, device, "vkResetFences", m_vk.vkResetFences);
    ok &= loadSymDevice(m_vk, device, "vkQueueSubmit", m_vk.vkQueueSubmit);
    ok &= loadSymDevice(m_vk, device, "vkCmdPipelineBarrier", m_vk.vkCmdPipelineBarrier);
    ok &= loadSymDevice(m_vk, device, "vkCmdCopyBufferToImage", m_vk.vkCmdCopyBufferToImage);
    ok &= loadSymDevice(m_vk, device, "vkCmdBeginRenderPass", m_vk.vkCmdBeginRenderPass);
    ok &= loadSymDevice(m_vk, device, "vkCmdEndRenderPass", m_vk.vkCmdEndRenderPass);
    ok &= loadSymDevice(m_vk, device, "vkCmdBindPipeline", m_vk.vkCmdBindPipeline);
    ok &= loadSymDevice(m_vk, device, "vkCmdBindDescriptorSets", m_vk.vkCmdBindDescriptorSets);
    ok &= loadSymDevice(m_vk, device, "vkCmdPushConstants", m_vk.vkCmdPushConstants);
    ok &= loadSymDevice(m_vk, device, "vkCmdSetViewport", m_vk.vkCmdSetViewport);
    ok &= loadSymDevice(m_vk, device, "vkCmdSetScissor", m_vk.vkCmdSetScissor);
    ok &= loadSymDevice(m_vk, device, "vkCmdDraw", m_vk.vkCmdDraw);
    ok &= loadSymDevice(m_vk, device, "vkCmdDispatch", m_vk.vkCmdDispatch);
    return ok;
}

void PrismDriverLoader::shutdown() {
    m_vk = {};
    if (m_libVulkanHandle) {
        ::dlclose(m_libVulkanHandle);
        m_libVulkanHandle = nullptr;
    }
    m_customActive = false;
    m_activeLabel = "System Vulkan";
}

} // namespace bitprism::render
