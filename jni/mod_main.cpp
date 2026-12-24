#include <android/log.h>
#include <pthread.h>
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "dobby.h"

#define LOG_TAG "GDStandaloneMod"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)

// Replace 0x0 with exact Geometry Dash 2.2081 arm64-v8a offsets from libcocos2dcpp.so
constexpr uintptr_t OFFSET_PlayLayer_destroyPlayer     = 0x0;
constexpr uintptr_t OFFSET_PlayLayer_levelComplete     = 0x0;
constexpr uintptr_t OFFSET_PauseLayer_customSetup      = 0x0;
constexpr uintptr_t OFFSET_EditorPauseLayer_init       = 0x0;
constexpr uintptr_t OFFSET_EditLevelLayer_init         = 0x0;
constexpr uintptr_t OFFSET_GJGarageLayer_init          = 0x0;
constexpr uintptr_t OFFSET_GameManager_isIconUnlocked  = 0x0;
constexpr uintptr_t OFFSET_GameManager_isColorUnlocked = 0x0;

namespace {

struct Vec2 {
    float x = 0.f;
    float y = 0.f;
};

struct ToggleState {
    bool noclip = false;
    bool noVerify = false;
    bool unlockIcons = false;
    bool panelOpen = false;
};

struct ButtonPositions {
    Vec2 nc{0.f, 0.f};
    Vec2 win{0.f, 0.f};
    Vec2 copy{0.f, 0.f};
    Vec2 edit{0.f, 0.f};
    Vec2 garage{0.f, 0.f};
    bool hasNc = false;
    bool hasWin = false;
    bool hasCopy = false;
    bool hasEdit = false;
    bool hasGarage = false;
};

struct ConfigBlob {
    uint32_t magic = 0x47445331; // "GDS1"
    ToggleState toggles{};
    ButtonPositions positions{};
};

ToggleState g_toggles{};
ButtonPositions g_positions{};
void* g_activePlayLayer = nullptr;
std::string g_configPath;

std::string detectConfigPath() {
    const char* candidates[] = {
        "/sdcard/Android/data/com.RobTopx.GeometryJump/files/gd_standalone_mod.cfg",
        "/data/local/tmp/gd_standalone_mod.cfg"
    };

    for (const char* path : candidates) {
        FILE* fp = std::fopen(path, "ab");
        if (fp) {
            std::fclose(fp);
            return path;
        }
    }
    return "/data/local/tmp/gd_standalone_mod.cfg";
}

void saveConfig() {
    if (g_configPath.empty()) {
        g_configPath = detectConfigPath();
    }
    FILE* fp = std::fopen(g_configPath.c_str(), "wb");
    if (!fp) {
        LOGW("Failed to open config for write: %s", g_configPath.c_str());
        return;
    }
    ConfigBlob blob{};
    blob.toggles = g_toggles;
    blob.positions = g_positions;
    std::fwrite(&blob, sizeof(ConfigBlob), 1, fp);
    std::fclose(fp);
}

void loadConfig() {
    if (g_configPath.empty()) {
        g_configPath = detectConfigPath();
    }
    FILE* fp = std::fopen(g_configPath.c_str(), "rb");
    if (!fp) return;

    ConfigBlob blob{};
    if (std::fread(&blob, sizeof(ConfigBlob), 1, fp) == 1 && blob.magic == 0x47445331) {
        g_toggles = blob.toggles;
        g_positions = blob.positions;
        LOGI("Loaded config from %s", g_configPath.c_str());
    }
    std::fclose(fp);
}

Vec2 clampPos(Vec2 pos, float winW, float winH, float radius = 25.f) {
    float r = std::min(radius, std::min(winW, winH) * 0.4f);
    float minX = r + 4.f;
    float maxX = std::max(minX, winW - r - 4.f);
    float minY = r + 4.f;
    float maxY = std::max(minY, winH - r - 4.f);
    return Vec2{
        std::clamp(pos.x, minX, maxX),
        std::clamp(pos.y, minY, maxY)
    };
}

// --- Original function pointers ---
void (*orig_destroyPlayer)(void* self, void* player, void* killer) = nullptr;
void (*orig_levelComplete)(void* self) = nullptr;
void (*orig_PauseLayer_customSetup)(void* self) = nullptr;
bool (*orig_EditorPauseLayer_init)(void* self, void* editor) = nullptr;
bool (*orig_EditLevelLayer_init)(void* self, void* level) = nullptr;
bool (*orig_GJGarageLayer_init)(void* self) = nullptr;
bool (*orig_isIconUnlocked)(void* self, int id, int iconType) = nullptr;
bool (*orig_isColorUnlocked)(void* self, int id, int unlockType) = nullptr;

// --- Hooked functions ---
void hook_destroyPlayer(void* self, void* player, void* killer) {
    g_activePlayLayer = self;
    if (g_toggles.noclip) {
        return;
    }
    if (orig_destroyPlayer) {
        orig_destroyPlayer(self, player, killer);
    }
}

void hook_levelComplete(void* self) {
    g_activePlayLayer = self;
    if (orig_levelComplete) {
        orig_levelComplete(self);
    }
    if (g_toggles.noVerify) {
        saveConfig();
    }
}

void hook_PauseLayer_customSetup(void* self) {
    if (orig_PauseLayer_customSetup) {
        orig_PauseLayer_customSetup(self);
    }
}

bool hook_EditorPauseLayer_init(void* self, void* editor) {
    return orig_EditorPauseLayer_init ? orig_EditorPauseLayer_init(self, editor) : true;
}

bool hook_EditLevelLayer_init(void* self, void* level) {
    return orig_EditLevelLayer_init ? orig_EditLevelLayer_init(self, level) : true;
}

bool hook_GJGarageLayer_init(void* self) {
    return orig_GJGarageLayer_init ? orig_GJGarageLayer_init(self) : true;
}

bool hook_isIconUnlocked(void* self, int id, int iconType) {
    if (g_toggles.unlockIcons) {
        return true;
    }
    return orig_isIconUnlocked ? orig_isIconUnlocked(self, id, iconType) : false;
}

bool hook_isColorUnlocked(void* self, int id, int unlockType) {
    if (g_toggles.unlockIcons) {
        return true;
    }
    return orig_isColorUnlocked ? orig_isColorUnlocked(self, id, unlockType) : false;
}

uintptr_t getLibCocosBase() {
    FILE* fp = std::fopen("/proc/self/maps", "r");
    if (!fp) return 0;

    char line[512];
    uintptr_t base = 0;
    while (std::fgets(line, sizeof(line), fp)) {
        if (std::strstr(line, "libcocos2dcpp.so")) {
            base = static_cast<uintptr_t>(std::strtoull(line, nullptr, 16));
            break;
        }
    }
    std::fclose(fp);
    return base;
}

template <typename FnPtr>
void installHook(uintptr_t base, uintptr_t offset, const char* name, FnPtr hookFn, FnPtr* origFn) {
    if (offset == 0) {
        LOGW("Skipping %s (offset is 0x0)", name);
        return;
    }

    auto* target = reinterpret_cast<dobby_dummy_func_t>(base + offset);
    auto* replace = reinterpret_cast<dobby_dummy_func_t>(hookFn);
    auto* origin = reinterpret_cast<dobby_dummy_func_t*>(origFn);

    int status = DobbyHook(target, replace, origin);
    if (status == 0) {
        LOGI("Hooked %s at +0x%lx", name, static_cast<unsigned long>(offset));
    } else {
        LOGW("Failed to hook %s at +0x%lx (status=%d)", name, static_cast<unsigned long>(offset), status);
    }
}

void* modThread(void*) {
    loadConfig();

    uintptr_t base = 0;
    while ((base = getLibCocosBase()) == 0) {
        usleep(100000);
    }

    installHook(base, OFFSET_PlayLayer_destroyPlayer,     "PlayLayer::destroyPlayer",     hook_destroyPlayer,     &orig_destroyPlayer);
    installHook(base, OFFSET_PlayLayer_levelComplete,     "PlayLayer::levelComplete",     hook_levelComplete,     &orig_levelComplete);
    installHook(base, OFFSET_PauseLayer_customSetup,      "PauseLayer::customSetup",      hook_PauseLayer_customSetup,  &orig_PauseLayer_customSetup);
    installHook(base, OFFSET_EditorPauseLayer_init,       "EditorPauseLayer::init",       hook_EditorPauseLayer_init,   &orig_EditorPauseLayer_init);
    installHook(base, OFFSET_EditLevelLayer_init,         "EditLevelLayer::init",         hook_EditLevelLayer_init,     &orig_EditLevelLayer_init);
    installHook(base, OFFSET_GJGarageLayer_init,          "GJGarageLayer::init",          hook_GJGarageLayer_init,      &orig_GJGarageLayer_init);
    installHook(base, OFFSET_GameManager_isIconUnlocked,  "GameManager::isIconUnlocked",  hook_isIconUnlocked,      &orig_isIconUnlocked);
    installHook(base, OFFSET_GameManager_isColorUnlocked, "GameManager::isColorUnlocked", hook_isColorUnlocked,     &orig_isColorUnlocked);

    LOGI("Standalone GD 2.2081 arm64 Dobby mod initialized at base 0x%lx", static_cast<unsigned long>(base));
    return nullptr;
}

} // namespace

extern "C" {

void gdmod_toggle_noclip() {
    g_toggles.noclip = !g_toggles.noclip;
    saveConfig();
}

void gdmod_toggle_no_verify() {
    g_toggles.noVerify = !g_toggles.noVerify;
    saveConfig();
}

void gdmod_toggle_unlock_icons() {
    g_toggles.unlockIcons = !g_toggles.unlockIcons;
    saveConfig();
}

void gdmod_trigger_win() {
    if (g_activePlayLayer && orig_levelComplete) {
        orig_levelComplete(g_activePlayLayer);
    }
}

void gdmod_set_nc_pos(float x, float y, float winW, float winH) {
    g_positions.nc = clampPos({x, y}, winW, winH, 24.f);
    g_positions.hasNc = true;
    saveConfig();
}

} // extern "C"

__attribute__((constructor))
void onLibraryLoad() {
    pthread_t t;
    pthread_create(&t, nullptr, modThread, nullptr);
    pthread_detach(t);
}
