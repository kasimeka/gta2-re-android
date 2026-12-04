/*
 * Copyright 2019 The Android Open Source Project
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

/**
 * @defgroup swappy_common Swappy common tools
 * Tools to be used with Swappy for OpenGL or Swappy for Vulkan.
 * @{
 */

#pragma once

#include <android/native_window.h>
#include <stdint.h>

/** @cond INTERNAL */

#define SWAPPY_SYSTEM_PROP_KEY_DISABLE "swappy.disable"

// Define this to 1 to enable all logging from Swappy, by default it is
// disabled in a release build and enabled in a debug build.
#ifndef ENABLE_SWAPPY_LOGGING
#define ENABLE_SWAPPY_LOGGING 0
#endif
/** @endcond */

/** Called before waiting to queue the frame to the composer. */
typedef void (*SwappyPreWaitCallback)(void*);

/** Called after the wait; CPU time of this frame, GPU time of the previous. */
typedef void (*SwappyPostWaitCallback)(void*, int64_t cpu_time_ns,
                                       int64_t gpu_time_ns);

/** Called before queueing the frame to the composer. */
typedef void (*SwappyPreSwapBuffersCallback)(void*);

/** Called after queueing the frame to the composer. */
typedef void (*SwappyPostSwapBuffersCallback)(
    void*, int64_t desiredPresentationTimeMillis);

/** Called at the start of a frame. */
typedef void (*SwappyStartFrameCallback)(void*, int currentFrame,
                                         int64_t desiredPresentationTimeMillis);

/** Called when the swap interval changed. */
typedef void (*SwappySwapIntervalChangedCallback)(void*);

/**
 * @brief Collection of callbacks to be called each frame to trace execution.
 * Any of them may be null; userData is passed as their first argument.
 */
typedef struct SwappyTracer {
  SwappyPreWaitCallback preWait;
  SwappyPostWaitCallback postWait;
  SwappyPreSwapBuffersCallback preSwapBuffers;
  SwappyPostSwapBuffersCallback postSwapBuffers;
  SwappyStartFrameCallback startFrame;
  void* userData;
  SwappySwapIntervalChangedCallback swapIntervalChanged;
} SwappyTracer;

/** @} */
