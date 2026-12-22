#include <android/log.h>
#include <dlfcn.h>
#include <jni.h>
#include <link.h>
#include <pthread.h>
#include <sys/mman.h>
#include <unistd.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "menu_dex.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "DOSTOYEVSKI", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "DOSTOYEVSKI", __VA_ARGS__)

namespace {

struct Vec2 {
    float x, y;
};

struct Vec3 {
    float x, y, z;
};

struct Il2CppArray {
    void* klass;
    void* monitor;
    void* bounds;
    uintptr_t max_length;
    void* vector[1];
};

struct PatchEntry {
    int cheat_id;
    uintptr_t vaddr;
    uint8_t patch[16];
    uint8_t orig[16];
    size_t len;
    bool saved;
};

// Cheat IDs match ModMenu.java:
// 0: Sınırsız Para (9.9M)
// 1: Bedava Alışveriş
// 2: Ölümsüzlük (God)
// 3: Açlık / Susuzluk Yok
// 4: Polis / Aranma Yok
// 5: Sınırsız Mermi
// 6: Sekmesiz Silah
// 7: 2x Hareket Hızı
// 8: Düşmeme (No Ragdoll)
// 9: NPC Bloklayamaz
// 10: Airbrake (flag)
// 11: Aimbot + Wallshot (flag)
// 12: Rapid Fire (flag)
// 13: Anti-Aim (flag)
PatchEntry g_patches[] = {
    { 0, 0x01E420B8, {0xe0, 0xcf, 0x92, 0x52, 0x00, 0x13, 0xa0, 0x72, 0xc0, 0x03, 0x5f, 0xd6}, {}, 12, false },
    { 1, 0x01F62344, {0x20, 0x00, 0x80, 0x52, 0xc0, 0x03, 0x5f, 0xd6}, {}, 8, false },
    { 2, 0x01F65388, {0xc0, 0x03, 0x5f, 0xd6}, {}, 4, false },
    { 3, 0x01F650F0, {0xc0, 0x03, 0x5f, 0xd6}, {}, 4, false },
    { 4, 0x02062F0C, {0x00, 0x00, 0x80, 0x52, 0xc0, 0x03, 0x5f, 0xd6}, {}, 8, false },
    { 4, 0x02063D28, {0xc0, 0x03, 0x5f, 0xd6}, {}, 4, false },
    { 5, 0x0207D830, {0x1f, 0x20, 0x03, 0xd5}, {}, 4, false },
    { 6, 0x02084354, {0xc0, 0x03, 0x5f, 0xd6}, {}, 4, false },
    { 7, 0x01F63C28, {0x00, 0x10, 0x20, 0x1e, 0xc0, 0x03, 0x5f, 0xd6}, {}, 8, false },
    { 8, 0x020F4F50, {0xc0, 0x03, 0x5f, 0xd6}, {}, 4, false },
    { 9, 0x02095F50, {0x00, 0x00, 0x80, 0x52, 0xc0, 0x03, 0x5f, 0xd6}, {}, 8, false },
};

uintptr_t g_il2cpp_base = 0;
pthread_mutex_t g_patch_lock = PTHREAD_MUTEX_INITIALIZER;

std::atomic<bool> g_airbrake{false};
std::atomic<bool> g_aimbot{false};
std::atomic<bool> g_rapid_fire{false};
std::atomic<bool> g_anti_aim{false};
std::atomic<int> g_pending_action{-1};
std::atomic<float> g_airbrake_speed{25.0f};
std::atomic<float> g_tp_distance{20.0f};
std::atomic<float> g_fov_deg{30.0f};

bool g_airbrake_init = false;
Vec3 g_airbrake_pos{0.f, 0.f, 0.f};
bool g_has_saved_pos = false;
Vec3 g_saved_pos{0.f, 0.f, 0.f};

int phdr_callback(struct dl_phdr_info* info, size_t, void*) {
    if (info->dlpi_name && std::strstr(info->dlpi_name, "libil2cpp.so")) {
        g_il2cpp_base = static_cast<uintptr_t>(info->dlpi_addr);
        return 1;
    }
    return 0;
}

bool write_mem(uintptr_t addr, const uint8_t* bytes, size_t len) {
    long page_sz = sysconf(_SC_PAGESIZE);
    uintptr_t page_start = addr & ~(static_cast<uintptr_t>(page_sz) - 1);
    uintptr_t page_end = (addr + len + page_sz - 1) & ~(static_cast<uintptr_t>(page_sz) - 1);
    size_t region = page_end - page_start;

    if (mprotect(reinterpret_cast<void*>(page_start), region, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) {
        LOGE("mprotect RWX failed at 0x%lx", static_cast<unsigned long>(addr));
        return false;
    }
    std::memcpy(reinterpret_cast<void*>(addr), bytes, len);
    __builtin___clear_cache(reinterpret_cast<char*>(addr), reinterpret_cast<char*>(addr + len));
    mprotect(reinterpret_cast<void*>(page_start), region, PROT_READ | PROT_EXEC);
    return true;
}

void init_orig_bytes() {
    for (auto& p : g_patches) {
        if (!p.saved) {
            std::memcpy(p.orig, reinterpret_cast<const void*>(g_il2cpp_base + p.vaddr), p.len);
            p.saved = true;
        }
    }
}

void apply_cheat(int id, bool enabled) {
    if (id == 10) { g_airbrake.store(enabled); return; }
    if (id == 11) { g_aimbot.store(enabled); return; }
    if (id == 12) { g_rapid_fire.store(enabled); return; }
    if (id == 13) { g_anti_aim.store(enabled); return; }
    pthread_mutex_lock(&g_patch_lock);
    if (g_il2cpp_base != 0) {
        for (auto& p : g_patches) {
            if (p.cheat_id == id && p.saved) {
                write_mem(g_il2cpp_base + p.vaddr, enabled ? p.patch : p.orig, p.len);
            }
        }
    }
    pthread_mutex_unlock(&g_patch_lock);
}

// --- IL2CPP UnityEngine dynamic helpers ---
struct MethodInfoStub {
    void* methodPointer;
};

using GetDomainFn = void* (*)();
using GetAssembliesFn = void** (*)(void*, size_t*);
using AssemblyGetImageFn = void* (*)(void*);
using ClassFromNameFn = void* (*)(void*, const char*, const char*);
using ClassGetMethodFn = MethodInfoStub* (*)(void*, const char*, int);
using ClassGetTypeFn = void* (*)(void*);
using TypeGetObjFn = void* (*)(void*);

using GetTransformFn = void* (*)(void*);
using GetVec3Fn = Vec3 (*)(void*);
using Rotate3fFn = void (*)(void*, float, float, float);
using GetMainCamFn = void* (*)();
using GetDeltaTimeFn = float (*)();
using FindObjectsOfTypeFn = Il2CppArray* (*)(void*);

GetTransformFn u_get_transform = nullptr;
GetVec3Fn u_get_position = nullptr;
GetVec3Fn u_get_forward = nullptr;
GetVec3Fn u_get_right = nullptr;
Rotate3fFn u_rotate_3f = nullptr;
GetMainCamFn u_get_main_cam = nullptr;
GetDeltaTimeFn u_get_delta_time = nullptr;
FindObjectsOfTypeFn u_find_objects_of_type = nullptr;
void* g_yaya_dovus_type_obj = nullptr;
bool g_unity_resolved = false;

void* find_il2cpp_class(const char* ns, const char* cls_name) {
    auto dom_get = reinterpret_cast<GetDomainFn>(g_il2cpp_base + 0x01d1f5d4);
    auto dom_asms = reinterpret_cast<GetAssembliesFn>(g_il2cpp_base + 0x01d1f5e0);
    auto asm_img = reinterpret_cast<AssemblyGetImageFn>(g_il2cpp_base + 0x01d1f0f0);
    auto cls_from_name = reinterpret_cast<ClassFromNameFn>(g_il2cpp_base + 0x01d1f128);

    void* domain = dom_get();
    if (!domain) return nullptr;
    size_t count = 0;
    void** asms = dom_asms(domain, &count);
    for (size_t i = 0; i < count; ++i) {
        void* img = asm_img(asms[i]);
        if (!img) continue;
        void* klass = cls_from_name(img, ns, cls_name);
        if (klass) return klass;
    }
    return nullptr;
}

void* find_il2cpp_method(const char* ns, const char* cls_name, const char* method_name, int argc) {
    auto cls_get_m = reinterpret_cast<ClassGetMethodFn>(g_il2cpp_base + 0x01d1f150);
    void* klass = find_il2cpp_class(ns, cls_name);
    if (!klass) return nullptr;
    MethodInfoStub* mi = cls_get_m(klass, method_name, argc);
    return (mi && mi->methodPointer) ? mi->methodPointer : nullptr;
}

void ensure_unity_helpers() {
    if (g_unity_resolved) return;
    static bool tried = false;
    u_get_transform = reinterpret_cast<GetTransformFn>(find_il2cpp_method("UnityEngine", "Component", "get_transform", 0));
    u_get_position = reinterpret_cast<GetVec3Fn>(find_il2cpp_method("UnityEngine", "Transform", "get_position", 0));
    u_get_forward = reinterpret_cast<GetVec3Fn>(find_il2cpp_method("UnityEngine", "Transform", "get_forward", 0));
    u_get_right = reinterpret_cast<GetVec3Fn>(find_il2cpp_method("UnityEngine", "Transform", "get_right", 0));
    u_rotate_3f = reinterpret_cast<Rotate3fFn>(find_il2cpp_method("UnityEngine", "Transform", "Rotate", 3));
    u_get_main_cam = reinterpret_cast<GetMainCamFn>(find_il2cpp_method("UnityEngine", "Camera", "get_main", 0));
    u_get_delta_time = reinterpret_cast<GetDeltaTimeFn>(find_il2cpp_method("UnityEngine", "Time", "get_deltaTime", 0));
    u_find_objects_of_type = reinterpret_cast<FindObjectsOfTypeFn>(find_il2cpp_method("UnityEngine", "Object", "FindObjectsOfType", 1));

    void* yd_cls = find_il2cpp_class("Hirt", "YayaDovus");
    if (yd_cls) {
        auto cls_get_type = reinterpret_cast<ClassGetTypeFn>(g_il2cpp_base + 0x01d1f1b8);
        auto type_get_obj = reinterpret_cast<TypeGetObjFn>(g_il2cpp_base + 0x01d1fa90);
        void* il2cpp_type = cls_get_type(yd_cls);
        if (il2cpp_type) g_yaya_dovus_type_obj = type_get_obj(il2cpp_type);
    }

    g_unity_resolved = (u_get_transform && u_get_position && u_get_forward && u_get_right && u_get_delta_time);
    if (!tried || g_unity_resolved) {
        tried = true;
        LOGI("Unity helpers resolved=%d (find=%p yd=%p rot=%p)",
             g_unity_resolved ? 1 : 0, u_find_objects_of_type, g_yaya_dovus_type_obj, u_rotate_3f);
    }
}

// --- Trampoline helper ---
void write_abs_jump(uint8_t* dst, uintptr_t target) {
    uint32_t ldr = 0x58000050;
    uint32_t br = 0xd61f0200;
    std::memcpy(dst, &ldr, 4);
    std::memcpy(dst + 4, &br, 4);
    std::memcpy(dst + 8, &target, 8);
}

template <typename Fn>
Fn install_trampoline(uintptr_t vaddr, void* hook_fn) {
    uintptr_t target = g_il2cpp_base + vaddr;
    void* tramp = mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (tramp == MAP_FAILED) return nullptr;
    auto* t = static_cast<uint8_t*>(tramp);
    std::memcpy(t, reinterpret_cast<const void*>(target), 16);
    write_abs_jump(t + 16, target + 16);
    __builtin___clear_cache(reinterpret_cast<char*>(t), reinterpret_cast<char*>(t + 32));

    uint8_t stub[16];
    write_abs_jump(stub, reinterpret_cast<uintptr_t>(hook_fn));
    write_mem(target, stub, 16);
    return reinterpret_cast<Fn>(tramp);
}

// --- Game function types ---
using UpdateFn = void (*)(void*);
using ReadInputFn = void (*)(void*, Vec2*, float*);
using KoyFn = void (*)(Vec3);
using VoidFn = void (*)();
using IntVoidFn = void (*)(int);
using GetPtrFn = void* (*)();
using GetBoolFn = bool (*)(void*);
using GetGameStateFn = void* (*)();
using AddRepFn = void (*)(void*, int, void*);
using SkipHoursFn = void (*)(void*, float);
using HedefFn = void* (*)(void*, Vec3, Vec3, float, float*);
using MotorCarptiFn = void (*)(void*, float, Vec3, void*, void*);

UpdateFn orig_PlayerController_Update = nullptr;
HedefFn orig_Silah_Hedef = nullptr;

// --- Aimbot + Wallshot target finder ---
void* find_best_yaya_in_fov(Vec3 origin, Vec3 dir, float max_dist, float fov_deg, float* out_dist) {
    if (!u_find_objects_of_type || !g_yaya_dovus_type_obj || !u_get_transform || !u_get_position) {
        return nullptr;
    }
    Il2CppArray* arr = u_find_objects_of_type(g_yaya_dovus_type_obj);
    if (!arr) return nullptr;

    auto is_alive = reinterpret_cast<GetBoolFn>(g_il2cpp_base + 0x0208F938);
    auto is_player = reinterpret_cast<GetBoolFn>(g_il2cpp_base + 0x0208F95C);

    float dir_len = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (dir_len < 1e-4f) return nullptr;
    float cos_thresh = std::cos(fov_deg * 3.14159265f / 180.0f);

    void* best = nullptr;
    float best_score = -1.0f;
    float best_dist = max_dist;

    for (uintptr_t i = 0; i < arr->max_length; ++i) {
        void* yd = arr->vector[i];
        if (!yd) continue;
        if (is_player(yd)) continue;
        if (!is_alive(yd)) continue;

        void* tr = u_get_transform(yd);
        if (!tr) continue;
        Vec3 pos = u_get_position(tr);
        pos.y += 1.2f;  // chest/head height

        float dx = pos.x - origin.x;
        float dy = pos.y - origin.y;
        float dz = pos.z - origin.z;
        float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (dist < 0.2f || dist > max_dist) continue;

        float dot = (dx * dir.x + dy * dir.y + dz * dir.z) / (dist * dir_len);
        if (dot >= cos_thresh && dot > best_score) {
            best_score = dot;
            best_dist = dist;
            best = yd;
        }
    }

    if (out_dist && best) *out_dist = best_dist;
    return best;
}

void kill_all_in_fov(void* self) {
    if (!u_find_objects_of_type || !g_yaya_dovus_type_obj || !u_get_transform || !u_get_position) return;

    void* cam = u_get_main_cam ? u_get_main_cam() : nullptr;
    void* dir_t = cam ? u_get_transform(cam) : u_get_transform(self);
    Vec3 origin = u_get_position(dir_t);
    Vec3 fwd = u_get_forward(dir_t);

    Il2CppArray* arr = u_find_objects_of_type(g_yaya_dovus_type_obj);
    if (!arr) return;

    auto is_alive = reinterpret_cast<GetBoolFn>(g_il2cpp_base + 0x0208F938);
    auto is_player = reinterpret_cast<GetBoolFn>(g_il2cpp_base + 0x0208F95C);
    auto motor_carpti = reinterpret_cast<MotorCarptiFn>(g_il2cpp_base + 0x0209674C);

    float cos_thresh = std::cos(g_fov_deg.load() * 3.14159265f / 180.0f);
    int killed = 0;
    for (uintptr_t i = 0; i < arr->max_length; ++i) {
        void* yd = arr->vector[i];
        if (!yd || is_player(yd) || !is_alive(yd)) continue;
        void* tr = u_get_transform(yd);
        if (!tr) continue;
        Vec3 pos = u_get_position(tr);
        pos.y += 1.0f;
        float dx = pos.x - origin.x;
        float dy = pos.y - origin.y;
        float dz = pos.z - origin.z;
        float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (dist < 0.1f || dist > 150.0f) continue;
        float dot = (dx * fwd.x + dy * fwd.y + dz * fwd.z) / dist;
        if (dot >= cos_thresh) {
            motor_carpti(yd, 999.0f, Vec3{0.0f, 15.0f, 0.0f}, nullptr, nullptr);
            ++killed;
        }
    }
    LOGI("FOV Kill All hit %d NPCs", killed);
}

void* hook_Silah_Hedef(void* ben, Vec3 bas, Vec3 yon, float boy, float* uzak) {
    if (g_aimbot.load() && g_unity_resolved) {
        float dist = boy;
        void* target = find_best_yaya_in_fov(bas, yon, boy + 50.0f, g_fov_deg.load(), &dist);
        if (target) {
            if (uzak) *uzak = dist;
            return target;
        }
    }
    return orig_Silah_Hedef(ben, bas, yon, boy, uzak);
}

void hook_PlayerController_Update(void* self) {
    ensure_unity_helpers();

    auto koy = reinterpret_cast<KoyFn>(g_il2cpp_base + 0x01FA7808);
    auto read_input = reinterpret_cast<ReadInputFn>(g_il2cpp_base + 0x020F75EC);

    // Rapid fire: adjust equipped weapon's atesAralik (offset 0x68)
    if (g_rapid_fire.load()) {
        auto get_elde = reinterpret_cast<GetPtrFn>(g_il2cpp_base + 0x0207F164);
        void* tur = get_elde();
        if (tur) {
            float* aralik = reinterpret_cast<float*>(reinterpret_cast<uint8_t*>(tur) + 0x68);
            if (*aralik > 0.03f) *aralik = 0.03f;
        }
    }

    // Anti-aim: spin character model only (camera unaffected)
    if (g_anti_aim.load() && u_rotate_3f && u_get_transform) {
        auto get_anim = reinterpret_cast<GetPtrFn>(g_il2cpp_base + 0x020871CC);
        void* anim = get_anim();
        if (anim) {
            void* tr = u_get_transform(anim);
            if (tr) u_rotate_3f(tr, 0.0f, 47.0f, 0.0f);
        }
    }

    int act = g_pending_action.exchange(-1);
    if (act != -1) {
        if (act == 0 && g_unity_resolved) {  // Forward TP
            void* pt = u_get_transform(self);
            Vec3 pos = u_get_position(pt);
            void* cam = u_get_main_cam ? u_get_main_cam() : nullptr;
            void* dir_t = cam ? u_get_transform(cam) : pt;
            Vec3 fwd = u_get_forward(dir_t);
            float dist = g_tp_distance.load();
            Vec3 dst{pos.x + fwd.x * dist, pos.y + fwd.y * dist + 1.0f, pos.z + fwd.z * dist};
            koy(dst);
            g_airbrake_pos = dst;
        } else if (act == 1 && g_unity_resolved) {  // +15m Up
            void* pt = u_get_transform(self);
            Vec3 pos = u_get_position(pt);
            Vec3 dst{pos.x, pos.y + 15.0f, pos.z};
            koy(dst);
            g_airbrake_pos = dst;
        } else if (act == 2 && g_unity_resolved) {  // Save pos
            void* pt = u_get_transform(self);
            g_saved_pos = u_get_position(pt);
            g_has_saved_pos = true;
            LOGI("Saved pos: %.1f, %.1f, %.1f", g_saved_pos.x, g_saved_pos.y, g_saved_pos.z);
        } else if (act == 3 && g_has_saved_pos) {  // Load pos
            koy(g_saved_pos);
            g_airbrake_pos = g_saved_pos;
        } else if (act == 4) {  // AliciyaGit
            reinterpret_cast<VoidFn>(g_il2cpp_base + 0x01FA7974)();
            g_airbrake_init = false;
        } else if (act == 5) {  // MotoruGetir
            reinterpret_cast<VoidFn>(g_il2cpp_base + 0x01FA80A8)();
        } else if (act == 6) {  // +1000 Rep
            void* gs = reinterpret_cast<GetGameStateFn>(g_il2cpp_base + 0x01F63858)();
            if (gs) reinterpret_cast<AddRepFn>(g_il2cpp_base + 0x01F66994)(gs, 1000, nullptr);
        } else if (act == 7) {  // +6 Hours
            void* gs = reinterpret_cast<GetGameStateFn>(g_il2cpp_base + 0x01F63858)();
            if (gs) reinterpret_cast<SkipHoursFn>(g_il2cpp_base + 0x01F64DEC)(gs, 6.0f);
        } else if (act == 8) {  // TestMenu.Open
            reinterpret_cast<VoidFn>(g_il2cpp_base + 0x01FA4748)();
        } else if (act == 9) {  // Give weapon (9mm + 99 mags)
            reinterpret_cast<IntVoidFn>(g_il2cpp_base + 0x02085D4C)(99);
            reinterpret_cast<VoidFn>(g_il2cpp_base + 0x02084988)();
            LOGI("Gave 9mm + 99 mags");
        } else if (act == 10 && g_unity_resolved) {  // Kill all in FOV
            kill_all_in_fov(self);
        }
    }

    if (g_airbrake.load() && g_unity_resolved) {
        void* pt = u_get_transform(self);
        if (!g_airbrake_init) {
            g_airbrake_pos = u_get_position(pt);
            g_airbrake_init = true;
        }

        Vec2 dir{0.f, 0.f};
        float target_speed = 0.f;
        read_input(self, &dir, &target_speed);

        void* cam = u_get_main_cam ? u_get_main_cam() : nullptr;
        void* dir_t = cam ? u_get_transform(cam) : pt;
        Vec3 fwd = u_get_forward(dir_t);
        Vec3 right = u_get_right(dir_t);
        float dt = u_get_delta_time();
        float speed = g_airbrake_speed.load();

        g_airbrake_pos.x += (fwd.x * dir.y + right.x * dir.x) * speed * dt;
        g_airbrake_pos.y += (fwd.y * dir.y + right.y * dir.x) * speed * dt;
        g_airbrake_pos.z += (fwd.z * dir.y + right.z * dir.x) * speed * dt;

        koy(g_airbrake_pos);
        return;
    }

    g_airbrake_init = false;
    orig_PlayerController_Update(self);
}

extern "C" JNIEXPORT void JNICALL native_setCheat(JNIEnv*, jclass, jint id, jboolean enabled) {
    LOGI("setCheat id=%d enabled=%d", static_cast<int>(id), enabled ? 1 : 0);
    apply_cheat(static_cast<int>(id), enabled == JNI_TRUE);
}

extern "C" JNIEXPORT void JNICALL native_doAction(JNIEnv*, jclass, jint id) {
    LOGI("doAction id=%d", static_cast<int>(id));
    g_pending_action.store(static_cast<int>(id));
}

extern "C" JNIEXPORT void JNICALL native_setAirbrakeSpeed(JNIEnv*, jclass, jfloat speed) {
    g_airbrake_speed.store(static_cast<float>(speed));
}

extern "C" JNIEXPORT void JNICALL native_setTpDistance(JNIEnv*, jclass, jfloat dist) {
    g_tp_distance.store(static_cast<float>(dist));
}

extern "C" JNIEXPORT void JNICALL native_setFov(JNIEnv*, jclass, jfloat fovDeg) {
    g_fov_deg.store(static_cast<float>(fovDeg));
}

jobject find_current_activity(JNIEnv* env) {
    jclass at_cls = env->FindClass("android/app/ActivityThread");
    if (!at_cls) {
        env->ExceptionClear();
        return nullptr;
    }
    jmethodID cur_at_m = env->GetStaticMethodID(at_cls, "currentActivityThread", "()Landroid/app/ActivityThread;");
    jobject at = env->CallStaticObjectMethod(at_cls, cur_at_m);
    if (!at) return nullptr;

    jfieldID acts_f = env->GetFieldID(at_cls, "mActivities", "Landroid/util/ArrayMap;");
    if (!acts_f) {
        env->ExceptionClear();
        return nullptr;
    }
    jobject map = env->GetObjectField(at, acts_f);
    if (!map) return nullptr;

    jclass map_cls = env->FindClass("java/util/Map");
    jmethodID vals_m = env->GetMethodID(map_cls, "values", "()Ljava/util/Collection;");
    jobject col = env->CallObjectMethod(map, vals_m);

    jclass col_cls = env->FindClass("java/util/Collection");
    jmethodID iter_m = env->GetMethodID(col_cls, "iterator", "()Ljava/util/Iterator;");
    jobject it = env->CallObjectMethod(col, iter_m);

    jclass it_cls = env->FindClass("java/util/Iterator");
    jmethodID has_next = env->GetMethodID(it_cls, "hasNext", "()Z");
    jmethodID next_m = env->GetMethodID(it_cls, "next", "()Ljava/lang/Object;");

    jobject found = nullptr;
    while (env->CallBooleanMethod(it, has_next)) {
        jobject rec = env->CallObjectMethod(it, next_m);
        if (!rec) continue;
        jclass rec_cls = env->GetObjectClass(rec);
        jfieldID paused_f = env->GetFieldID(rec_cls, "paused", "Z");
        jfieldID act_f = env->GetFieldID(rec_cls, "activity", "Landroid/app/Activity;");
        jboolean paused = env->GetBooleanField(rec, paused_f);
        jobject act = env->GetObjectField(rec, act_f);
        if (act && !paused) {
            found = env->NewLocalRef(act);
            env->DeleteLocalRef(act);
            env->DeleteLocalRef(rec_cls);
            env->DeleteLocalRef(rec);
            break;
        }
        if (act) env->DeleteLocalRef(act);
        env->DeleteLocalRef(rec_cls);
        env->DeleteLocalRef(rec);
    }

    env->DeleteLocalRef(it_cls);
    env->DeleteLocalRef(it);
    env->DeleteLocalRef(col_cls);
    env->DeleteLocalRef(col);
    env->DeleteLocalRef(map_cls);
    env->DeleteLocalRef(map);
    env->DeleteLocalRef(at);
    env->DeleteLocalRef(at_cls);
    return found;
}

void* menu_thread(void*) {
    LOGI("Dostoyevski mod thread started");

    while (g_il2cpp_base == 0) {
        dl_iterate_phdr(phdr_callback, nullptr);
        if (g_il2cpp_base == 0) usleep(100000);
    }
    LOGI("libil2cpp.so base = 0x%lx", static_cast<unsigned long>(g_il2cpp_base));

    init_orig_bytes();
    const int default_on[] = {0, 1, 2, 3, 4, 5, 6, 8, 9};
    for (int id : default_on) {
        apply_cheat(id, true);
    }

    orig_PlayerController_Update = install_trampoline<UpdateFn>(0x020F7DD4, reinterpret_cast<void*>(&hook_PlayerController_Update));
    orig_Silah_Hedef = install_trampoline<HedefFn>(0x020837A8, reinterpret_cast<void*>(&hook_Silah_Hedef));
    LOGI("Hooks installed: Update=%p Hedef=%p", orig_PlayerController_Update, orig_Silah_Hedef);

    JavaVM* vm = nullptr;
    auto* vm_ptr = reinterpret_cast<JavaVM* volatile*>(g_il2cpp_base + 0x0463F580);
    for (int i = 0; i < 100; ++i) {
        vm = *vm_ptr;
        if (vm != nullptr) break;
        usleep(100000);
    }
    if (!vm) {
        LOGE("JavaVM* still null at 0x0463F580");
        return nullptr;
    }

    JNIEnv* env = nullptr;
    if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK || !env) {
        LOGE("AttachCurrentThread failed");
        return nullptr;
    }

    jobject activity = nullptr;
    for (int i = 0; i < 150; ++i) {
        activity = find_current_activity(env);
        if (activity) break;
        usleep(100000);
    }
    if (!activity) {
        LOGE("Activity not found");
        vm->DetachCurrentThread();
        return nullptr;
    }

    jobject dex_buf = env->NewDirectByteBuffer(const_cast<uint8_t*>(MENU_DEX), static_cast<jlong>(MENU_DEX_LEN));
    jclass act_cls = env->GetObjectClass(activity);
    jmethodID get_cl = env->GetMethodID(act_cls, "getClassLoader", "()Ljava/lang/ClassLoader;");
    jobject parent_cl = env->CallObjectMethod(activity, get_cl);

    jclass dex_cl_cls = env->FindClass("dalvik/system/InMemoryDexClassLoader");
    jmethodID dex_cl_ctor = env->GetMethodID(dex_cl_cls, "<init>", "(Ljava/nio/ByteBuffer;Ljava/lang/ClassLoader;)V");
    jobject dex_cl = env->NewObject(dex_cl_cls, dex_cl_ctor, dex_buf, parent_cl);

    jmethodID load_cls = env->GetMethodID(dex_cl_cls, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    jstring cls_name = env->NewStringUTF("com.nyx.modmenu.ModMenu");
    jclass menu_cls = static_cast<jclass>(env->CallObjectMethod(dex_cl, load_cls, cls_name));

    if (!menu_cls || env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        LOGE("Failed to load ModMenu class");
        vm->DetachCurrentThread();
        return nullptr;
    }

    JNINativeMethod methods[] = {
        { "setCheat", "(IZ)V", reinterpret_cast<void*>(native_setCheat) },
        { "doAction", "(I)V", reinterpret_cast<void*>(native_doAction) },
        { "setAirbrakeSpeed", "(F)V", reinterpret_cast<void*>(native_setAirbrakeSpeed) },
        { "setTpDistance", "(F)V", reinterpret_cast<void*>(native_setTpDistance) },
        { "setFov", "(F)V", reinterpret_cast<void*>(native_setFov) },
    };
    if (env->RegisterNatives(menu_cls, methods, 5) != JNI_OK) {
        LOGE("RegisterNatives failed");
        vm->DetachCurrentThread();
        return nullptr;
    }

    jmethodID init_m = env->GetStaticMethodID(menu_cls, "init", "(Landroid/app/Activity;)V");
    env->CallStaticVoidMethod(menu_cls, init_m, activity);
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }

    LOGI("ModMenu initialized!");
    vm->DetachCurrentThread();
    return nullptr;
}

__attribute__((constructor))
void on_load() {
    pthread_t tid;
    pthread_create(&tid, nullptr, menu_thread, nullptr);
    pthread_detach(tid);
}

}  // namespace
