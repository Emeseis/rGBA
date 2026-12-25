#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <unordered_map>

// Minimal official Khronos Vulkan Loader/Layer C ABI definitions so CI builds
// without requiring a separate Vulkan SDK installation.
namespace vkabi {

#if defined(_WIN32) && !defined(_WIN64)
#define VK_CALL __stdcall
#else
#define VK_CALL
#endif

struct VkInstance_T;
struct VkPhysicalDevice_T;
struct VkDevice_T;
struct VkQueue_T;
struct VkAllocationCallbacks;
struct VkPresentInfoKHR;

using VkInstance = VkInstance_T*;
using VkPhysicalDevice = VkPhysicalDevice_T*;
using VkDevice = VkDevice_T*;
using VkQueue = VkQueue_T*;
using VkStructureType = int32_t;
using VkResult = int32_t;

constexpr VkResult kVkSuccess = 0;
constexpr VkResult kVkErrorInitFailed = -3;
constexpr VkStructureType kStructureTypeLoaderInstanceCreateInfo = 47;
constexpr VkStructureType kStructureTypeLoaderDeviceCreateInfo = 48;
constexpr int32_t kLayerLinkInfo = 0;
constexpr int32_t kLayerNegotiateInterfaceStruct = 1;

using PFN_vkVoidFunction = void(VK_CALL*)();
using PFN_vkGetInstanceProcAddr = PFN_vkVoidFunction(VK_CALL*)(VkInstance, const char*);
using PFN_vkGetDeviceProcAddr = PFN_vkVoidFunction(VK_CALL*)(VkDevice, const char*);
using PFN_vkGetPhysicalDeviceProcAddr = PFN_vkVoidFunction(VK_CALL*)(VkInstance, const char*);

using PFN_vkCreateInstance = VkResult(VK_CALL*)(const void*, const VkAllocationCallbacks*, VkInstance*);
using PFN_vkDestroyInstance = void(VK_CALL*)(VkInstance, const VkAllocationCallbacks*);
using PFN_vkCreateDevice = VkResult(VK_CALL*)(VkPhysicalDevice, const void*, const VkAllocationCallbacks*, VkDevice*);
using PFN_vkDestroyDevice = void(VK_CALL*)(VkDevice, const VkAllocationCallbacks*);
using PFN_vkQueuePresentKHR = VkResult(VK_CALL*)(VkQueue, const VkPresentInfoKHR*);

struct VkBaseInStructure {
    VkStructureType sType;
    const VkBaseInStructure* pNext;
};

struct VkLayerInstanceLink {
    VkLayerInstanceLink* pNext;
    PFN_vkGetInstanceProcAddr pfnNextGetInstanceProcAddr;
    PFN_vkGetPhysicalDeviceProcAddr pfnNextGetPhysicalDeviceProcAddr;
};

struct VkLayerInstanceCreateInfo {
    VkStructureType sType;
    const void* pNext;
    int32_t function;
    union {
        VkLayerInstanceLink* pLayerInfo;
        void* pfnSetInstanceLoaderData;
    } u;
};

struct VkLayerDeviceLink {
    VkLayerDeviceLink* pNext;
    PFN_vkGetInstanceProcAddr pfnNextGetInstanceProcAddr;
    PFN_vkGetDeviceProcAddr pfnNextGetDeviceProcAddr;
};

struct VkLayerDeviceCreateInfo {
    VkStructureType sType;
    const void* pNext;
    int32_t function;
    union {
        VkLayerDeviceLink* pLayerInfo;
        void* pfnSetDeviceLoaderData;
    } u;
};

struct VkNegotiateLayerInterface {
    int32_t sType;
    void* pNext;
    uint32_t loaderLayerInterfaceVersion;
    PFN_vkGetInstanceProcAddr pfnGetInstanceProcAddr;
    PFN_vkGetDeviceProcAddr pfnGetDeviceProcAddr;
    PFN_vkGetPhysicalDeviceProcAddr pfnGetPhysicalDeviceProcAddr;
};

} // namespace vkabi

namespace {

using namespace vkabi;

constexpr int64_t kNsPerSec = 1000000000LL;
constexpr int64_t kConfigReloadIntervalNs = 150000000LL; // 150 ms
constexpr int64_t kSpinMarginNs = 1500000LL;             // 1.5 ms busy-wait tail for exact pacing

struct InstanceDispatch {
    VkInstance instance = nullptr;
    PFN_vkGetInstanceProcAddr getInstanceProcAddr = nullptr;
    PFN_vkDestroyInstance destroyInstance = nullptr;
};

struct DeviceDispatch {
    PFN_vkGetDeviceProcAddr getDeviceProcAddr = nullptr;
    PFN_vkDestroyDevice destroyDevice = nullptr;
    PFN_vkQueuePresentKHR queuePresentKHR = nullptr;
};

std::mutex g_dispatchMutex;
std::unordered_map<void*, InstanceDispatch> g_instanceDispatch;
std::unordered_map<void*, DeviceDispatch> g_deviceDispatch;

void* dispatchKey(const void* handle) {
    if (handle == nullptr) {
        return nullptr;
    }
    return *reinterpret_cast<void* const*>(handle);
}

int64_t nowMonotonicNs() {
    static const int64_t freq = []() {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return (f.QuadPart > 0) ? f.QuadPart : 1LL;
    }();
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    const int64_t secs = counter.QuadPart / freq;
    const int64_t rem = counter.QuadPart % freq;
    return secs * kNsPerSec + (rem * kNsPerSec) / freq;
}

double parseFpsString(const char* text) {
    if (text == nullptr || text[0] == '\0') {
        return 0.0;
    }
    char* endPtr = nullptr;
    const double fps = std::strtod(text, &endPtr);
    if (endPtr == text || fps <= 1.0 || fps > 1000.0) {
        return 0.0;
    }
    return fps;
}

int64_t readPeriodNsFromEnvOrFile(int64_t nowNs) {
    static thread_local bool initialized = false;
    static thread_local int64_t cachedPeriodNs = 0;
    static thread_local int64_t lastCheckNs = 0;
    static thread_local DWORD lastWriteLow = 0;
    static thread_local DWORD lastWriteHigh = 0;
    static thread_local char cachedFilePath[MAX_PATH]{};

    if (!initialized) {
        initialized = true;
        char envBuf[64]{};
        if (GetEnvironmentVariableA("RGBA_TARGET_FPS", envBuf, sizeof(envBuf)) > 0) {
            const double envFps = parseFpsString(envBuf);
            cachedPeriodNs = (envFps > 0.0)
                                 ? static_cast<int64_t>(static_cast<double>(kNsPerSec) / envFps)
                                 : 0;
        }
        GetEnvironmentVariableA("RGBA_TARGET_FPS_FILE", cachedFilePath, sizeof(cachedFilePath));
    }

    if (cachedFilePath[0] != '\0' && (nowNs - lastCheckNs) >= kConfigReloadIntervalNs) {
        lastCheckNs = nowNs;
        WIN32_FILE_ATTRIBUTE_DATA attr{};
        if (GetFileAttributesExA(cachedFilePath, GetFileExInfoStandard, &attr) != FALSE) {
            if (attr.ftLastWriteTime.dwLowDateTime != lastWriteLow
                || attr.ftLastWriteTime.dwHighDateTime != lastWriteHigh) {
                lastWriteLow = attr.ftLastWriteTime.dwLowDateTime;
                lastWriteHigh = attr.ftLastWriteTime.dwHighDateTime;
                HANDLE hFile = CreateFileA(
                    cachedFilePath,
                    GENERIC_READ,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    nullptr,
                    OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL,
                    nullptr);
                if (hFile != INVALID_HANDLE_VALUE) {
                    char buf[64]{};
                    DWORD bytesRead = 0;
                    if (ReadFile(hFile, buf, sizeof(buf) - 1, &bytesRead, nullptr) != FALSE
                        && bytesRead > 0) {
                        buf[bytesRead] = '\0';
                        const double fps = parseFpsString(buf);
                        cachedPeriodNs = (fps > 0.0)
                                             ? static_cast<int64_t>(static_cast<double>(kNsPerSec) / fps)
                                             : 0;
                    }
                    CloseHandle(hFile);
                }
            }
        }
    }

    return cachedPeriodNs;
}

void paceFrame() {
    const int64_t nowNs = nowMonotonicNs();
    const int64_t periodNs = readPeriodNsFromEnvOrFile(nowNs);

    static thread_local int64_t nextFrameNs = 0;

    if (periodNs <= 0) {
        nextFrameNs = 0;
        return;
    }

    // First frame or return after pause / unlimited fast-forward: re-anchor without catch-up burst
    if (nextFrameNs == 0 || (nowNs - nextFrameNs) > (periodNs * 2)) {
        nextFrameNs = nowNs + periodNs;
        return;
    }

    if (nowNs < nextFrameNs) {
        const int64_t remainingNs = nextFrameNs - nowNs;
        if (remainingNs > kSpinMarginNs) {
            const DWORD sleepMs = static_cast<DWORD>((remainingNs - kSpinMarginNs) / 1000000LL);
            if (sleepMs > 0) {
                Sleep(sleepMs);
            }
        }
        while (nowMonotonicNs() < nextFrameNs) {
            YieldProcessor();
        }
    }

    nextFrameNs += periodNs;
}

VkLayerInstanceCreateInfo* findInstanceLayerLink(const void* pCreateInfo) {
    auto* node = const_cast<VkBaseInStructure*>(static_cast<const VkBaseInStructure*>(pCreateInfo));
    while (node != nullptr) {
        if (node->sType == kStructureTypeLoaderInstanceCreateInfo) {
            auto* layerInfo = reinterpret_cast<VkLayerInstanceCreateInfo*>(node);
            if (layerInfo->function == kLayerLinkInfo) {
                return layerInfo;
            }
        }
        node = const_cast<VkBaseInStructure*>(node->pNext);
    }
    return nullptr;
}

VkLayerDeviceCreateInfo* findDeviceLayerLink(const void* pCreateInfo) {
    auto* node = const_cast<VkBaseInStructure*>(static_cast<const VkBaseInStructure*>(pCreateInfo));
    while (node != nullptr) {
        if (node->sType == kStructureTypeLoaderDeviceCreateInfo) {
            auto* layerInfo = reinterpret_cast<VkLayerDeviceCreateInfo*>(node);
            if (layerInfo->function == kLayerLinkInfo) {
                return layerInfo;
            }
        }
        node = const_cast<VkBaseInStructure*>(node->pNext);
    }
    return nullptr;
}

VkResult VK_CALL layer_vkCreateInstance(const void* pCreateInfo,
                                        const VkAllocationCallbacks* pAllocator,
                                        VkInstance* pInstance) {
    VkLayerInstanceCreateInfo* chainInfo = findInstanceLayerLink(pCreateInfo);
    if (chainInfo == nullptr || chainInfo->u.pLayerInfo == nullptr) {
        return kVkErrorInitFailed;
    }

    const PFN_vkGetInstanceProcAddr nextGetInstanceProcAddr =
        chainInfo->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    // Advance layer link chain for downstream layers/ICD
    chainInfo->u.pLayerInfo = chainInfo->u.pLayerInfo->pNext;

    const auto nextCreateInstance =
        reinterpret_cast<PFN_vkCreateInstance>(nextGetInstanceProcAddr(nullptr, "vkCreateInstance"));
    if (nextCreateInstance == nullptr) {
        return kVkErrorInitFailed;
    }

    const VkResult result = nextCreateInstance(pCreateInfo, pAllocator, pInstance);
    if (result == kVkSuccess && pInstance != nullptr && *pInstance != nullptr) {
        InstanceDispatch disp;
        disp.instance = *pInstance;
        disp.getInstanceProcAddr = nextGetInstanceProcAddr;
        disp.destroyInstance = reinterpret_cast<PFN_vkDestroyInstance>(
            nextGetInstanceProcAddr(*pInstance, "vkDestroyInstance"));
        std::lock_guard<std::mutex> lock(g_dispatchMutex);
        g_instanceDispatch[dispatchKey(*pInstance)] = disp;
    }
    return result;
}

void VK_CALL layer_vkDestroyInstance(VkInstance instance, const VkAllocationCallbacks* pAllocator) {
    PFN_vkDestroyInstance nextDestroy = nullptr;
    if (instance != nullptr) {
        void* key = dispatchKey(instance);
        std::lock_guard<std::mutex> lock(g_dispatchMutex);
        const auto it = g_instanceDispatch.find(key);
        if (it != g_instanceDispatch.end()) {
            nextDestroy = it->second.destroyInstance;
            g_instanceDispatch.erase(it);
        }
    }
    if (nextDestroy != nullptr) {
        nextDestroy(instance, pAllocator);
    }
}

VkResult VK_CALL layer_vkCreateDevice(VkPhysicalDevice physicalDevice,
                                      const void* pCreateInfo,
                                      const VkAllocationCallbacks* pAllocator,
                                      VkDevice* pDevice) {
    VkLayerDeviceCreateInfo* chainInfo = findDeviceLayerLink(pCreateInfo);
    if (chainInfo == nullptr || chainInfo->u.pLayerInfo == nullptr) {
        return kVkErrorInitFailed;
    }

    const PFN_vkGetInstanceProcAddr nextGetInstanceProcAddr =
        chainInfo->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    const PFN_vkGetDeviceProcAddr nextGetDeviceProcAddr =
        chainInfo->u.pLayerInfo->pfnNextGetDeviceProcAddr;
    // Advance layer link chain for downstream layers/ICD
    chainInfo->u.pLayerInfo = chainInfo->u.pLayerInfo->pNext;

    VkInstance parentInstance = nullptr;
    if (physicalDevice != nullptr) {
        std::lock_guard<std::mutex> lock(g_dispatchMutex);
        const auto it = g_instanceDispatch.find(dispatchKey(physicalDevice));
        if (it != g_instanceDispatch.end()) {
            parentInstance = it->second.instance;
        }
    }

    const auto nextCreateDevice =
        reinterpret_cast<PFN_vkCreateDevice>(nextGetInstanceProcAddr(parentInstance, "vkCreateDevice"));
    if (nextCreateDevice == nullptr) {
        return kVkErrorInitFailed;
    }

    const VkResult result = nextCreateDevice(physicalDevice, pCreateInfo, pAllocator, pDevice);
    if (result == kVkSuccess && pDevice != nullptr && *pDevice != nullptr) {
        DeviceDispatch disp;
        disp.getDeviceProcAddr = nextGetDeviceProcAddr;
        disp.destroyDevice = reinterpret_cast<PFN_vkDestroyDevice>(
            nextGetDeviceProcAddr(*pDevice, "vkDestroyDevice"));
        disp.queuePresentKHR = reinterpret_cast<PFN_vkQueuePresentKHR>(
            nextGetDeviceProcAddr(*pDevice, "vkQueuePresentKHR"));
        std::lock_guard<std::mutex> lock(g_dispatchMutex);
        g_deviceDispatch[dispatchKey(*pDevice)] = disp;
    }
    return result;
}

void VK_CALL layer_vkDestroyDevice(VkDevice device, const VkAllocationCallbacks* pAllocator) {
    PFN_vkDestroyDevice nextDestroy = nullptr;
    if (device != nullptr) {
        void* key = dispatchKey(device);
        std::lock_guard<std::mutex> lock(g_dispatchMutex);
        const auto it = g_deviceDispatch.find(key);
        if (it != g_deviceDispatch.end()) {
            nextDestroy = it->second.destroyDevice;
            g_deviceDispatch.erase(it);
        }
    }
    if (nextDestroy != nullptr) {
        nextDestroy(device, pAllocator);
    }
}

VkResult VK_CALL layer_vkQueuePresentKHR(VkQueue queue, const VkPresentInfoKHR* pPresentInfo) {
    PFN_vkQueuePresentKHR nextPresent = nullptr;
    if (queue != nullptr) {
        void* key = dispatchKey(queue);
        std::lock_guard<std::mutex> lock(g_dispatchMutex);
        const auto it = g_deviceDispatch.find(key);
        if (it != g_deviceDispatch.end()) {
            nextPresent = it->second.queuePresentKHR;
        }
    }
    VkResult result = kVkSuccess;
    if (nextPresent != nullptr) {
        result = nextPresent(queue, pPresentInfo);
    }
    paceFrame();
    return result;
}

} // namespace

extern "C" {

PFN_vkVoidFunction VK_CALL vkGetDeviceProcAddr(VkDevice device, const char* pName) {
    if (pName == nullptr) {
        return nullptr;
    }
    if (std::strcmp(pName, "vkGetDeviceProcAddr") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&vkGetDeviceProcAddr);
    }
    if (std::strcmp(pName, "vkDestroyDevice") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&layer_vkDestroyDevice);
    }
    if (std::strcmp(pName, "vkQueuePresentKHR") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&layer_vkQueuePresentKHR);
    }

    PFN_vkGetDeviceProcAddr nextGet = nullptr;
    if (device != nullptr) {
        std::lock_guard<std::mutex> lock(g_dispatchMutex);
        const auto it = g_deviceDispatch.find(dispatchKey(device));
        if (it != g_deviceDispatch.end()) {
            nextGet = it->second.getDeviceProcAddr;
        }
    }
    return (nextGet != nullptr) ? nextGet(device, pName) : nullptr;
}

PFN_vkVoidFunction VK_CALL vkGetInstanceProcAddr(VkInstance instance, const char* pName) {
    if (pName == nullptr) {
        return nullptr;
    }
    if (std::strcmp(pName, "vkGetInstanceProcAddr") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&vkGetInstanceProcAddr);
    }
    if (std::strcmp(pName, "vkGetDeviceProcAddr") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&vkGetDeviceProcAddr);
    }
    if (std::strcmp(pName, "vkCreateInstance") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&layer_vkCreateInstance);
    }
    if (std::strcmp(pName, "vkDestroyInstance") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&layer_vkDestroyInstance);
    }
    if (std::strcmp(pName, "vkCreateDevice") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&layer_vkCreateDevice);
    }
    if (std::strcmp(pName, "vkDestroyDevice") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&layer_vkDestroyDevice);
    }
    if (std::strcmp(pName, "vkQueuePresentKHR") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&layer_vkQueuePresentKHR);
    }

    PFN_vkGetInstanceProcAddr nextGet = nullptr;
    if (instance != nullptr) {
        std::lock_guard<std::mutex> lock(g_dispatchMutex);
        const auto it = g_instanceDispatch.find(dispatchKey(instance));
        if (it != g_instanceDispatch.end()) {
            nextGet = it->second.getInstanceProcAddr;
        }
    }
    return (nextGet != nullptr) ? nextGet(instance, pName) : nullptr;
}

VkResult VK_CALL vkNegotiateLoaderLayerInterfaceVersion(VkNegotiateLayerInterface* pVersionStruct) {
    if (pVersionStruct == nullptr || pVersionStruct->sType != kLayerNegotiateInterfaceStruct) {
        return kVkErrorInitFailed;
    }
    if (pVersionStruct->loaderLayerInterfaceVersion >= 2) {
        pVersionStruct->loaderLayerInterfaceVersion = 2;
        pVersionStruct->pfnGetInstanceProcAddr = &vkGetInstanceProcAddr;
        pVersionStruct->pfnGetDeviceProcAddr = &vkGetDeviceProcAddr;
        pVersionStruct->pfnGetPhysicalDeviceProcAddr = nullptr;
    }
    return kVkSuccess;
}

BOOL WINAPI DllMain(HINSTANCE /*hinstDLL*/, DWORD fdwReason, LPVOID /*lpvReserved*/) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        timeBeginPeriod(1);
    } else if (fdwReason == DLL_PROCESS_DETACH) {
        timeEndPeriod(1);
    }
    return TRUE;
}

} // extern "C"
