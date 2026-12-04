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

#pragma once

#include <sched.h>

#include <string>
#include <vector>

namespace swappy {

std::string to_string(int value);

class CpuInfo {
 public:
  struct Cpu {
    int id;
    long frequency;
  };

  CpuInfo();

  unsigned int getNumberOfCpus() const;

  unsigned int getNumberOfLittleCores() const;

  cpu_set_t getLittleCoresMask() const;

 private:
  std::vector<Cpu> mCpus;

  unsigned int mNumberOfLittleCores = 0;

  cpu_set_t mLittleCoresMask;
};

}  // namespace swappy
