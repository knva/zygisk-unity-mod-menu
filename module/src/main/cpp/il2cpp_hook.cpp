//
// Created by Perfare on 2020/7/4.
//

#include "il2cpp_hook.h"

#include <algorithm>
#include <cinttypes>
#include <cstring>
#include <limits>

#include <dlfcn.h>
#include <unistd.h>

#include "dobby.h"
#include "il2cpp-class.h"
#include "il2cpp-tabledefs.h"
#include "xdl.h"

#define DO_API(r, n, p) r (*n) p
#include "il2cpp-api-functions.h"
#undef DO_API

namespace {

struct RuntimeFields {
    FieldInfo *np = nullptr;
    FieldInfo *hp = nullptr;
    FieldInfo *isEnemy = nullptr;
    FieldInfo *chargeTurn = nullptr;
};

RuntimeFields fields;
bool hooksInstalled = false;

constexpr int kMaxNp = 30000;
constexpr int kServantSkillCount = 3;

void *(*org_get_BattleSvtData)(void *thisPtr) = nullptr;
void *(*org_getSelfSkillInfo)(void *thisPtr, int index) = nullptr;
int (*org_getNowHp)(void *thisPtr) = nullptr;
int (*org_getMaxHp)(void *thisPtr) = nullptr;
int (*org_getAttackType)(void *thisPtr, void *command) = nullptr;
bool (*org_turnProgressing)(void *thisPtr,
                            Il2CppArray *fieldIndiv,
                            void *logic,
                            bool isAlive,
                            void *actionData) = nullptr;
void (*org_Update)(void *thisPtr) = nullptr;

FieldInfo *resolveField(Il2CppClass *klass, const char *name) {
    if (klass == nullptr || name == nullptr) {
        return nullptr;
    }

    auto *field = il2cpp_class_get_field_from_name(klass, name);
    if (field == nullptr) {
        LOGE("IL2CPP field not found: %s", name);
        return nullptr;
    }

    LOGI("IL2CPP field %s offset: 0x%zx", name, il2cpp_field_get_offset(field));
    return field;
}

const MethodInfo *resolveMethod(Il2CppClass *klass, const char *name, int argumentCount) {
    if (klass == nullptr || name == nullptr) {
        return nullptr;
    }

    auto *method = il2cpp_class_get_method_from_name(klass, name, argumentCount);
    if (method == nullptr || method->methodPointer == nullptr) {
        LOGE("IL2CPP method not found: %s(%d)", name, argumentCount);
        return nullptr;
    }
    return method;
}

bool hookMethod(Il2CppClass *klass,
                const char *name,
                int argumentCount,
                void *replacement,
                void **original) {
    auto *method = resolveMethod(klass, name, argumentCount);
    if (method == nullptr || replacement == nullptr || original == nullptr) {
        return false;
    }

    const int result = DobbyHook(reinterpret_cast<void *>(method->methodPointer),
                                 reinterpret_cast<dobby_dummy_func_t>(replacement),
                                 reinterpret_cast<dobby_dummy_func_t *>(original));
    if (result != 0) {
        LOGE("DobbyHook failed for %s(%d): %d", name, argumentCount, result);
        return false;
    }

    LOGI("Hooked %s(%d) at %p", name, argumentCount, method->methodPointer);
    return true;
}

bool readBoolField(void *object, FieldInfo *field) {
    if (object == nullptr || field == nullptr || il2cpp_field_get_value == nullptr) {
        return false;
    }

    bool value = false;
    il2cpp_field_get_value(reinterpret_cast<Il2CppObject *>(object), field, &value);
    return value;
}

void writeIntField(void *object, FieldInfo *field, int32_t value) {
    if (object == nullptr || field == nullptr || il2cpp_field_set_value == nullptr) {
        return;
    }

    il2cpp_field_set_value(reinterpret_cast<Il2CppObject *>(object), field, &value);
}

bool isEnemy(void *servantData) {
    return readBoolField(servantData, fields.isEnemy);
}

int scaleHp(int value, int32_t multiplier) {
    const auto scaled = static_cast<int64_t>(value) * multiplier;
    if (scaled > std::numeric_limits<int>::max()) {
        return std::numeric_limits<int>::max();
    }
    if (scaled < std::numeric_limits<int>::min()) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(scaled);
}

} // namespace

void il2cpp_api_init(void *handle) {
    LOGI("il2cpp_handle: %p", handle);

#define DO_API(r, n, p) {                                  \
        n = (r (*) p)xdl_sym(handle, #n, nullptr);         \
        if (n == nullptr) {                                \
            LOGW("api not found %s", #n);                 \
        }                                                   \
    }
#include "il2cpp-api-functions.h"
#undef DO_API

    if (il2cpp_domain_get_assemblies == nullptr ||
        il2cpp_domain_get == nullptr ||
        il2cpp_is_vm_thread == nullptr ||
        il2cpp_thread_attach == nullptr) {
        LOGE("Failed to initialize required IL2CPP API");
        return;
    }

    while (!il2cpp_is_vm_thread(nullptr)) {
        LOGI("Waiting for il2cpp_init...");
        sleep(1);
    }

    auto *domain = il2cpp_domain_get();
    if (domain == nullptr) {
        LOGE("IL2CPP domain is unavailable");
        return;
    }
    il2cpp_thread_attach(domain);
}

void *replace_get_BattleSvtData(void *thisPtr) {
    return org_get_BattleSvtData != nullptr ? org_get_BattleSvtData(thisPtr) : nullptr;
}

void *replace_getSelfSkillInfo(void *thisPtr, int index) {
    return org_getSelfSkillInfo != nullptr ? org_getSelfSkillInfo(thisPtr, index) : nullptr;
}

int replace_getNowHp(void *thisPtr) {
    if (org_getNowHp == nullptr) {
        return 0;
    }

    const int value = org_getNowHp(thisPtr);
    if (!readdata.hpMultiplierEnabled || isEnemy(thisPtr)) {
        return value;
    }

    const int32_t multiplier = std::clamp(readdata.hpMultiplier, int32_t{1}, int32_t{100});
    return scaleHp(value, multiplier);
}

int replace_getMaxHp(void *thisPtr) {
    if (org_getMaxHp == nullptr) {
        return 0;
    }

    const int value = org_getMaxHp(thisPtr);
    if (!readdata.hpMultiplierEnabled || isEnemy(thisPtr)) {
        return value;
    }

    const int32_t multiplier = std::clamp(readdata.hpMultiplier, int32_t{1}, int32_t{100});
    return scaleHp(value, multiplier);
}

int replace_getAttackType(void *thisPtr, void *command) {
    if (thisPtr != nullptr && readdata.instantKill) {
        attackInProgress.store(true, std::memory_order_release);
    }

    return org_getAttackType != nullptr ? org_getAttackType(thisPtr, command) : 0;
}

bool replace_turnProgressing(void *thisPtr,
                             Il2CppArray *fieldIndiv,
                             void *logic,
                             bool isAlive,
                             void *actionData) {
    if (thisPtr != nullptr) {
        attackInProgress.store(false, std::memory_order_release);
    }

    if (org_turnProgressing == nullptr) {
        return false;
    }
    return org_turnProgressing(thisPtr, fieldIndiv, logic, isAlive, actionData);
}

void replace_Update(void *thisPtr) {
    readSharedDataFromFile(path.c_str(), &readdata);

    if (thisPtr != nullptr && org_get_BattleSvtData != nullptr) {
        void *servantData = org_get_BattleSvtData(thisPtr);
        if (servantData != nullptr) {
            const bool enemy = isEnemy(servantData);

            if (!enemy) {
                if (readdata.maxNp) {
                    writeIntField(servantData, fields.np, kMaxNp);
                }

                if (readdata.noSkillCooldown && org_getSelfSkillInfo != nullptr) {
                    for (int i = 0; i < kServantSkillCount; ++i) {
                        void *skillInfo = org_getSelfSkillInfo(servantData, i);
                        writeIntField(skillInfo, fields.chargeTurn, 0);
                    }
                }
            } else if (readdata.instantKill &&
                       attackInProgress.load(std::memory_order_acquire)) {
                // BattleServantData.hp is <hp>k__BackingField at 0x16c in 2.129.0.
                writeIntField(servantData, fields.hp, 0);
            }
        }
    }

    if (org_Update != nullptr) {
        org_Update(thisPtr);
    }
}

void hook_function() {
    if (hooksInstalled) {
        return;
    }

    auto domain = il2cpp_domain_get();
    if (domain == nullptr || il2cpp_domain_get_assemblies == nullptr) {
        LOGE("Unable to access IL2CPP domain");
        return;
    }

    size_t assemblyCount = 0;
    auto assemblies = il2cpp_domain_get_assemblies(domain, &assemblyCount);
    const Il2CppImage *gameImage = nullptr;
    for (size_t i = 0; i < assemblyCount; ++i) {
        auto *image = il2cpp_assembly_get_image(assemblies[i]);
        if (image != nullptr &&
            strcmp(il2cpp_image_get_name(image), "Assembly-CSharp.dll") == 0) {
            gameImage = image;
            break;
        }
    }

    if (gameImage == nullptr) {
        LOGE("Assembly-CSharp.dll not found");
        return;
    }

    auto *actorClass = il2cpp_class_from_name(gameImage, "", "BattleActorControl");
    auto *servantClass = il2cpp_class_from_name(gameImage, "", "BattleServantData");
    auto *skillClass = il2cpp_class_from_name(gameImage, "", "BattleSkillInfoData");
    if (actorClass == nullptr || servantClass == nullptr || skillClass == nullptr) {
        LOGE("Required FGO battle class not found");
        return;
    }

    // Field names and offsets are taken from com.bilibili.fatego_2.129.0.cs.
    fields.np = resolveField(servantClass, "np");
    fields.hp = resolveField(servantClass, "<hp>k__BackingField");
    fields.isEnemy = resolveField(servantClass, "isEnemy");
    fields.chargeTurn = resolveField(skillClass, "<chargeTurn>k__BackingField");
    if (fields.np == nullptr || fields.hp == nullptr || fields.isEnemy == nullptr ||
        fields.chargeTurn == nullptr) {
        LOGE("Required FGO battle field not found; hooks skipped");
        return;
    }

    bool success = true;
    success &= hookMethod(actorClass,
                          "get_BattleSvtData",
                          0,
                          reinterpret_cast<void *>(replace_get_BattleSvtData),
                          reinterpret_cast<void **>(&org_get_BattleSvtData));
    success &= hookMethod(servantClass,
                          "getSelfSkillInfo",
                          1,
                          reinterpret_cast<void *>(replace_getSelfSkillInfo),
                          reinterpret_cast<void **>(&org_getSelfSkillInfo));
    success &= hookMethod(servantClass,
                          "getAttackType",
                          1,
                          reinterpret_cast<void *>(replace_getAttackType),
                          reinterpret_cast<void **>(&org_getAttackType));
    success &= hookMethod(servantClass,
                          "turnProgressing",
                          4,
                          reinterpret_cast<void *>(replace_turnProgressing),
                          reinterpret_cast<void **>(&org_turnProgressing));
    success &= hookMethod(servantClass,
                          "getNowHp",
                          0,
                          reinterpret_cast<void *>(replace_getNowHp),
                          reinterpret_cast<void **>(&org_getNowHp));
    success &= hookMethod(servantClass,
                          "getMaxHp",
                          0,
                          reinterpret_cast<void *>(replace_getMaxHp),
                          reinterpret_cast<void **>(&org_getMaxHp));
    success &= hookMethod(actorClass,
                          "Update",
                          0,
                          reinterpret_cast<void *>(replace_Update),
                          reinterpret_cast<void **>(&org_Update));

    hooksInstalled = success;
    LOGI("FGO battle hooks %s", success ? "installed" : "incomplete");
}
