#include <android/log.h>
#include <pthread.h>
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include "dobby.h"

#define LOG_TAG "GDStandaloneMod"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)

// Replace 0x0 with exact Geometry Dash 2.2081 arm64-v8a offsets from libcocos2dcpp.so
constexpr uintptr_t OFFSET_PlayLayer_destroyPlayer      = 0x0;
constexpr uintptr_t OFFSET_PlayLayer_levelComplete      = 0x0;
constexpr uintptr_t OFFSET_PauseLayer_customSetup       = 0x0;
constexpr uintptr_t OFFSET_EditorPauseLayer_init        = 0x0;
constexpr uintptr_t OFFSET_EditLevelLayer_init          = 0x0;
constexpr uintptr_t OFFSET_GJGarageLayer_init           = 0x0;
constexpr uintptr_t OFFSET_GameManager_isIconUnlocked   = 0x0;
constexpr uintptr_t OFFSET_GameManager_isColorUnlocked  = 0x0;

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

ToggleState g_toggles{};
ButtonPositions g_positions{};
void* g_activePlayLayer = nullptr;

constexpr const char* CONFIG_PATH = "/data/local/tmp/gd_standalone_mod.cfg";

void saveConfig() {
    FILE* fp = std::fopen(CONFIG_PATH, "wb");
    if (!fp) return;
    std::fwrite(&g_toggles, sizeof(ToggleState), 1, fp);
    std::fwrite(&g_positions, sizeof(ButtonPositions), 1, fp);
    std::fclose(fp);
}

void loadConfig() {
    FILE* fp = std::fopen(CONFIG_PATH, "rb");
    if (!fp) return;
    ToggleState t{};
    ButtonPositions p{};
    if (std::fread(&t, sizeof(ToggleState), 1, fp) == 1) {
        g_toggles = t;
    }
    if (std::fread(&p, sizeof(ButtonPositions), 1, fp) == 1) {
        g_positions = p;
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
    // Attach standalone Cocos2d pause buttons/panel here once cocos2d symbol offsets are bound
}

bool hook_EditorPauseLayer_init(void* self, void* editor) {
    bool ok = orig_EditorPauseLayer_init ? orig_EditorPauseLayer_init(self, editor) : true;
    // Keep editor pause buttons enabled and level editable
    return ok;
}

bool hook_EditLevelLayer_init(void* self, void* level) {
    bool ok = orig_EditLevelLayer_init ? orig_EditLevelLayer_init(self, level) : true;
    // Apply no-verify flag if enabled
    return ok;
}

bool hook_GJGarageLayer_init(void* self) {
    bool ok = orig_GJGarageLayer_init ? orig_GJGarageLayer_init(self) : true;
    // Attach garage icon toggle button here once cocos2d symbol offsets are bound
    return ok;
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

void installHook(uintptr_t base, uintptr_t offset, const char* name, void* hookFn, void** origFn) {
    if (offset == 0) {
        LOGW("Skipping %s (offset is 0x0)", name);
        return;
    }
    void* target = reinterpret_cast<void*>(base + offset);
    if (DobbyHook(target, hookFn, origFn) == 0) {
        LOGI("Hooked %s at +0x%lx", name, static_cast<unsigned long>(offset));
    } else {
        LOGW("Failed to hook %s at +0x%lx", name, static_cast<unsigned long>(offset));
    }
}

void* modThread(void*) {
    loadConfig();

    uintptr_t base = 0;
    while ((base = getLibCocosBase()) == 0) {
        usleep(100000);
    }

    installHook(base, OFFSET_PlayLayer_destroyPlayer, "PlayLayer::destroyPlayer",
                reinterpret_cast<void*>(hook_destroyPlayer),
                reinterpret_cast<void**>(&orig_destroyPlayer));

    installHook(base, OFFSET_PlayLayer_levelComplete, "PlayLayer::levelComplete",
                reinterpret_cast<void*>(hook_levelComplete),
                reinterpret_cast<void**>(&orig_levelComplete));

    installHook(base, OFFSET_PauseLayer_customSetup, "PauseLayer::customSetup",
                reinterpret_cast<void*>(hook_PauseLayer_customSetup),
                reinterpret_cast<void**>(&orig_PauseLayer_customSetup));

    installHook(base, OFFSET_EditorPauseLayer_init, "EditorPauseLayer::init",
                reinterpret_cast<void*>(hook_EditorPauseLayer_init),
                reinterpret_cast<void**>(&orig_EditorPauseLayer_init));

    installHook(base, OFFSET_EditLevelLayer_init, "EditLevelLayer::init",
                reinterpret_cast<void*>(hook_EditLevelLayer_init),
                reinterpret_cast<void**>(&orig_EditLevelLayer_init));

    installHook(base, OFFSET_GJGarageLayer_init, "GJGarageLayer::init",
                reinterpret_cast<void*>(hook_GJGarageLayer_init),
                reinterpret_cast<void**>(&orig_GJGarageLayer_init));

    installHook(base, OFFSET_GameManager_isIconUnlocked, "GameManager::isIconUnlocked",
                reinterpret_cast<void*>(hook_isIconUnlocked),
                reinterpret_cast<void**>(&orig_isIconUnlocked));

    installHook(base, OFFSET_GameManager_isColorUnlocked, "GameManager::isColorUnlocked",
                reinterpret_cast<void*>(hook_isColorUnlocked),
                reinterpret_cast<void**>(&orig_isColorUnlocked));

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
