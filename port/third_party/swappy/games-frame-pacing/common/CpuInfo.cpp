/*
 * Copyright 2018 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "CpuInfo.h"

#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>

namespace {

bool startsWith(std::string &mainStr, const char *toMatch) {
    // std::string::find returns 0 if toMatch is found at beginning
    return mainStr.find(toMatch) == 0;
}

std::string ReadFile(const std::string &path) {
    char buf[10240];
    FILE *fp = fopen(path.c_str(), "r");
    if (fp == nullptr) return std::string();

    fgets(buf, 10240, fp);
    fclose(fp);
    return std::string(buf);
}

}  // anonymous namespace

namespace swappy {

std::string to_string(int n) {
    constexpr int kBufSize = 12;  // strlen("−2147483648")+1
    static char buf[kBufSize];
    snprintf(buf, kBufSize, "%d", n);
    return buf;
}

CpuInfo::CpuInfo() {
    const auto BUFFER_LENGTH = 10240;

    char buf[BUFFER_LENGTH];
    FILE *fp = fopen("/proc/cpuinfo", "r");

    if (!fp) {
        return;
    }

    long mMinFrequency = std::numeric_limits<long>::max();

    while (fgets(buf, BUFFER_LENGTH, fp) != NULL) {
        buf[strlen(buf) - 1] = '\0';  // eat the newline fgets() stores
        std::string line = buf;

        if (startsWith(line, "processor")) {
            Cpu core;
            core.id = mCpus.size();

            auto core_path =
                std::string("/sys/devices/system/cpu/cpu") + to_string(core.id);

            auto frequency = ReadFile(core_path + "/cpufreq/cpuinfo_max_freq");

            core.frequency = atol(frequency.c_str());

            mMinFrequency = std::min(mMinFrequency, core.frequency);

            mCpus.push_back(core);
        }
    }
    fclose(fp);

    CPU_ZERO(&mLittleCoresMask);

    for (auto cpu : mCpus) {
        if (cpu.frequency == mMinFrequency) {
            ++mNumberOfLittleCores;
            CPU_SET(cpu.id, &mLittleCoresMask);
        }
    }
}

unsigned int CpuInfo::getNumberOfCpus() const { return mCpus.size(); }

unsigned int CpuInfo::getNumberOfLittleCores() const {
    return mNumberOfLittleCores;
}

cpu_set_t CpuInfo::getLittleCoresMask() const { return mLittleCoresMask; }

}  // namespace swappy
