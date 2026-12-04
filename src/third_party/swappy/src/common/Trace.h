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

#include <android/trace.h>
#include <dlfcn.h>

#include <cstdint>

namespace gamesdk {

// ATrace_setCounter is API 29, above this app's minSdk.
inline void setTraceCounter(const char *name, int64_t value) {
  using ATrace_setCounter_type = void (*)(const char *, int64_t);
  static const auto setCounter = reinterpret_cast<ATrace_setCounter_type>(
      dlsym(RTLD_DEFAULT, "ATrace_setCounter"));
  if (setCounter && ATrace_isEnabled()) setCounter(name, value);
}

struct ScopedTrace {
  ScopedTrace(const char *name) {
    if (!ATrace_isEnabled()) {
      return;
    }

    ATrace_beginSection(name);
    mIsTracing = true;
  }

  ~ScopedTrace() {
    if (mIsTracing) {
      ATrace_endSection();
    }
  }

 private:
  bool mIsTracing = false;
};

}  // namespace gamesdk

#define PASTE_HELPER_HELPER(a, b) a##b
#define PASTE_HELPER(a, b) PASTE_HELPER_HELPER(a, b)
#define TRACE_CALL() \
  gamesdk::ScopedTrace PASTE_HELPER(scopedTrace, __LINE__)(__PRETTY_FUNCTION__)
#define TRACE_INT(name, value) gamesdk::setTraceCounter(name, value)
#define TRACE_ENABLED() ATrace_isEnabled()
