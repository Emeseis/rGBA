#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <dlfcn.h>
#include <sys/stat.h>

namespace {

constexpr int64_t kNsPerSec = 1000000000LL;
constexpr int64_t kConfigReloadIntervalNs = 150000000LL; // 150 ms

int64_t nowMonotonicNs() {
    struct timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return static_cast<int64_t>(now.tv_sec) * kNsPerSec + now.tv_nsec;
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
    static thread_local time_t lastMtime = 0;
    static thread_local long lastMtimeNs = 0;

    const char* filePath = std::getenv("RGBA_TARGET_FPS_FILE");
    if (!initialized) {
        initialized = true;
        const double envFps = parseFpsString(std::getenv("RGBA_TARGET_FPS"));
        cachedPeriodNs = (envFps > 0.0) ? static_cast<int64_t>(static_cast<double>(kNsPerSec) / envFps) : 0;
    }

    if (filePath != nullptr && filePath[0] != '\0' && (nowNs - lastCheckNs) >= kConfigReloadIntervalNs) {
        lastCheckNs = nowNs;
        struct stat st{};
        if (stat(filePath, &st) == 0) {
            if (st.st_mtim.tv_sec != lastMtime || st.st_mtim.tv_nsec != lastMtimeNs) {
                lastMtime = st.st_mtim.tv_sec;
                lastMtimeNs = st.st_mtim.tv_nsec;
                if (FILE* f = std::fopen(filePath, "r")) {
                    char buf[64]{};
                    if (std::fgets(buf, sizeof(buf), f) != nullptr) {
                        const double fps = parseFpsString(buf);
                        cachedPeriodNs = (fps > 0.0)
                                             ? static_cast<int64_t>(static_cast<double>(kNsPerSec) / fps)
                                             : 0;
                    }
                    std::fclose(f);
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

    // First frame or return after pause/fast-forward: re-anchor cleanly without catch-up burst
    if (nextFrameNs == 0 || (nowNs - nextFrameNs) > (periodNs * 2)) {
        nextFrameNs = nowNs + periodNs;
        return;
    }

    if (nowNs < nextFrameNs) {
        struct timespec target{};
        target.tv_sec = static_cast<time_t>(nextFrameNs / kNsPerSec);
        target.tv_nsec = static_cast<long>(nextFrameNs % kNsPerSec);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &target, nullptr);
    }

    nextFrameNs += periodNs;
}

} // namespace

extern "C" {

void glXSwapBuffers(void* dpy, unsigned long drawable) {
    using Fn = void (*)(void*, unsigned long);
    static Fn realFn = reinterpret_cast<Fn>(dlsym(RTLD_NEXT, "glXSwapBuffers"));
    if (realFn != nullptr) {
        realFn(dpy, drawable);
    }
    paceFrame();
}

unsigned int eglSwapBuffers(void* dpy, void* surface) {
    using Fn = unsigned int (*)(void*, void*);
    static Fn realFn = reinterpret_cast<Fn>(dlsym(RTLD_NEXT, "eglSwapBuffers"));
    unsigned int result = 1;
    if (realFn != nullptr) {
        result = realFn(dpy, surface);
    }
    paceFrame();
    return result;
}

} // extern "C"
