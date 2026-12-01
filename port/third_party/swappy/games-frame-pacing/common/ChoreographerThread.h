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

#include <android/choreographer.h>
#include <android/looper.h>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>

#include "Thread.h"

namespace swappy {

// Registers with the NDK AChoreographer on a looper thread of its own.
class ChoreographerThread {
 public:
  using RefreshRateChangedCallback = std::function<void()>;
  using ChoreographerCallback = std::function<void(
      std::optional<std::chrono::nanoseconds> sfToVsyncDelay)>;

  ChoreographerThread(ChoreographerCallback onChoreographer,
                      RefreshRateChangedCallback onRefreshRateChanged);
  ~ChoreographerThread();

  void postFrameCallbacks();

  bool isInitialized() { return mInitialized; }

 private:
  void looperThread();
  void scheduleNextFrameCallback() REQUIRES(mWaitingMutex);
  void onChoreographer(std::optional<std::chrono::nanoseconds> sfToVsyncDelay);

  // API 30 and 33, above this app's minSdk, so looked up at runtime.
  using PFN_AChoreographer_postVsyncCallback =
      void (*)(AChoreographer *choreographer,
               AChoreographer_vsyncCallback callback, void *data);
  using PFN_AChoreographerFrameCallbackData_getPreferredFrameTimelineIndex =
      size_t (*)(const AChoreographerFrameCallbackData *data);
  using PFN_AChoreographerFrameCallbackData_getFrameTimelineNanos =
      int64_t (*)(const AChoreographerFrameCallbackData *data, size_t index);
  using PFN_AChoreographer_refreshRateCallback =
      void (*)(AChoreographer *choreographer,
               AChoreographer_refreshRateCallback callback, void *data);

  PFN_AChoreographer_postVsyncCallback mAChoreographer_postVsyncCallback =
      nullptr;
  PFN_AChoreographerFrameCallbackData_getPreferredFrameTimelineIndex
      mAChoreographerFrameCallbackData_getPreferredFrameTimelineIndex = nullptr;
  PFN_AChoreographerFrameCallbackData_getFrameTimelineNanos
      mAChoreographerFrameCallbackData_getFrameTimelineExpectedPresentationTimeNanos =
          nullptr;
  PFN_AChoreographerFrameCallbackData_getFrameTimelineNanos
      mAChoreographerFrameCallbackData_getFrameTimelineDeadlineNanos = nullptr;
  PFN_AChoreographer_refreshRateCallback
      mAChoreographer_registerRefreshRateCallback = nullptr;
  PFN_AChoreographer_refreshRateCallback
      mAChoreographer_unregisterRefreshRateCallback = nullptr;
  void *mLibAndroid = nullptr;
  Thread mThread;
  std::condition_variable mWaitingCondition;
  ALooper *mLooper GUARDED_BY(mWaitingMutex) = nullptr;
  bool mThreadRunning GUARDED_BY(mWaitingMutex) = false;
  AChoreographer *mChoreographer GUARDED_BY(mWaitingMutex) = nullptr;
  RefreshRateChangedCallback mOnRefreshRateChanged;

  std::mutex mWaitingMutex;
  int mCallbacksBeforeIdle GUARDED_BY(mWaitingMutex) = 0;
  ChoreographerCallback mCallback;
  bool mInitialized = false;

  static constexpr int MAX_CALLBACKS_BEFORE_IDLE = 10;
};

}  // namespace swappy
