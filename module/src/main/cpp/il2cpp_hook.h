//
// Created by Perfare on 2020/7/4.
//

#ifndef ZYGISK_IL2CPPDUMPER_IL2CPP_HOOK_H
#define ZYGISK_IL2CPPDUMPER_IL2CPP_HOOK_H
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>

#include "game.h"
#include "log.h"


typedef struct {
    bool maxNp = false;
    bool noSkillCooldown = false;
    bool hpMultiplierEnabled = false;
    int32_t hpMultiplier = 1;
    bool instantKill = false;

} SharedData;

inline SharedData readdata;
inline SharedData writedata;
inline std::atomic_bool attackInProgress{false};
static std::string path = "/data/data/" + std::string(GamePackageName) + "/files/sharedata.bin";
static void readSharedDataFromFile(const char* filename, SharedData* data) {
    if (filename == nullptr || data == nullptr) {
        return;
    }

    FILE* file = fopen(filename, "rb");
    if (file == NULL) {
        return;
    }

    if (fread(data, sizeof(SharedData), 1, file) != 1) {
        LOGW("Shared data is incomplete");
    }
    fclose(file);
}
static void writeSharedDataToFile(const char* filename, const SharedData* data) {
    if (filename == nullptr || data == nullptr) {
        return;
    }

    FILE* file = fopen(filename, "wb");
    if (file == NULL) {
        LOGW("Unable to open shared data file");
        return;
    }

    if (fwrite(data, sizeof(SharedData), 1, file) != 1) {
        LOGW("Unable to write shared data");
    }
    fclose(file);
}

void il2cpp_api_init(void *handle);
void hook_function();

#endif //ZYGISK_IL2CPPDUMPER_IL2CPP_HOOK_H
