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

#include "ChoreographerThread.h"

#include <dlfcn.h>
#include <pthread.h>
#include <sched.h>
#include <unistd.h>

#include "CpuInfo.h"
#include "Trace.h"

namespace swappy {

using namespace std::chrono_literals;

ChoreographerThread::ChoreographerThread(
    ChoreographerCallback onChoreographer,
    RefreshRateChangedCallback onRefreshRateChanged)
    : mOnRefreshRateChanged(onRefreshRateChanged), mCallback(onChoreographer) {
    mLibAndroid = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
    if (mLibAndroid == nullptr) {
        return;
    }

    mAChoreographer_registerRefreshRateCallback =
        reinterpret_cast<PFN_AChoreographer_refreshRateCallback>(
            dlsym(mLibAndroid, "AChoreographer_registerRefreshRateCallback"));

    mAChoreographer_unregisterRefreshRateCallback =
        reinterpret_cast<PFN_AChoreographer_refreshRateCallback>(
            dlsym(mLibAndroid, "AChoreographer_unregisterRefreshRateCallback"));

    mAChoreographer_postVsyncCallback =
        reinterpret_cast<PFN_AChoreographer_postVsyncCallback>(
            dlsym(mLibAndroid, "AChoreographer_postVsyncCallback"));

    mAChoreographerFrameCallbackData_getPreferredFrameTimelineIndex =
        reinterpret_cast<
            PFN_AChoreographerFrameCallbackData_getPreferredFrameTimelineIndex>(
            dlsym(mLibAndroid,
                  "AChoreographerFrameCallbackData_"
                  "getPreferredFrameTimelineIndex"));

    mAChoreographerFrameCallbackData_getFrameTimelineExpectedPresentationTimeNanos =
        reinterpret_cast<
            PFN_AChoreographerFrameCallbackData_getFrameTimelineNanos>(
            dlsym(mLibAndroid,
                  "AChoreographerFrameCallbackData_"
                  "getFrameTimelineExpectedPresentationTimeNanos"));

    mAChoreographerFrameCallbackData_getFrameTimelineDeadlineNanos =
        reinterpret_cast<
            PFN_AChoreographerFrameCallbackData_getFrameTimelineNanos>(
            dlsym(mLibAndroid,
                  "AChoreographerFrameCallbackData_"
                  "getFrameTimelineDeadlineNanos"));

    if (mAChoreographer_postVsyncCallback) {
        if (!mAChoreographerFrameCallbackData_getPreferredFrameTimelineIndex ||
            !mAChoreographerFrameCallbackData_getFrameTimelineExpectedPresentationTimeNanos ||
            !mAChoreographerFrameCallbackData_getFrameTimelineDeadlineNanos) {
            return;
        }
    }

    std::unique_lock<std::mutex> lock(mWaitingMutex);
    // create a new ALooper thread to get Choreographer events
    mThreadRunning = true;
    mThread = Thread([this]() { looperThread(); });

    // Wait for the choreographer to be initialized with 1 second timeout.
    mWaitingCondition.wait_for(lock, 1s, [&]() REQUIRES(mWaitingMutex) {
        return mChoreographer != nullptr;
    });

    if (mChoreographer != nullptr) {
        mInitialized = true;
    }
}

ChoreographerThread::~ChoreographerThread() {
    if (mLibAndroid != nullptr) dlclose(mLibAndroid);
    {
        std::lock_guard<std::mutex> lock(mWaitingMutex);
        if (!mLooper) {
            return;
        }
        ALooper_acquire(mLooper);
        mThreadRunning = false;
        ALooper_wake(mLooper);
    }
    mThread.join();
    ALooper_release(mLooper);
}

void ChoreographerThread::looperThread() {
    int outFd, outEvents;
    void *outData;
    std::lock_guard<std::mutex> lock(mWaitingMutex);

    mLooper = ALooper_prepare(0);
    if (!mLooper) {
        return;
    }

    mChoreographer = AChoreographer_getInstance();
    if (!mChoreographer) {
        return;
    }

    AChoreographer_refreshRateCallback callback = [](int64_t vsyncPeriodNanos,
                                                     void *data) {
        reinterpret_cast<ChoreographerThread *>(data)->mOnRefreshRateChanged();
    };

    if (mAChoreographer_registerRefreshRateCallback && mOnRefreshRateChanged) {
        mAChoreographer_registerRefreshRateCallback(mChoreographer, callback,
                                                    this);
    }
    mWaitingCondition.notify_all();

    // Keep this thread on the little cores (or CPU 0).
    CpuInfo cpu;
    cpu_set_t cpu_set;
    CPU_ZERO(&cpu_set);
    CPU_SET(0, &cpu_set);

    if (cpu.getNumberOfCpus() > 0 && cpu.getNumberOfLittleCores() > 0) {
        cpu_set = cpu.getLittleCoresMask();
    }

    sched_setaffinity(gettid(), sizeof(cpu_set), &cpu_set);

    pthread_setname_np(pthread_self(), "SwappyChoreographer");

    while (mThreadRunning) {
        // mutex should be unlocked before sleeping on pollOnce
        mWaitingMutex.unlock();
        ALooper_pollOnce(-1, &outFd, &outEvents, &outData);
        mWaitingMutex.lock();
    }
    if (mAChoreographer_unregisterRefreshRateCallback &&
        mOnRefreshRateChanged) {
        mAChoreographer_unregisterRefreshRateCallback(mChoreographer, callback,
                                                      this);
    }
}

void ChoreographerThread::scheduleNextFrameCallback() {
    if (mAChoreographer_postVsyncCallback) {
        AChoreographer_vsyncCallback frameCallback = [](const AChoreographerFrameCallbackData
                                                            *frameData,
                                                        void *data) {
            auto *me = reinterpret_cast<ChoreographerThread *>(data);

            const auto idx =
                me->mAChoreographerFrameCallbackData_getPreferredFrameTimelineIndex(
                    frameData);
            const auto expectedVsync =
                me->mAChoreographerFrameCallbackData_getFrameTimelineExpectedPresentationTimeNanos(
                    frameData, idx);
            const auto expectedDeadline =
                me->mAChoreographerFrameCallbackData_getFrameTimelineDeadlineNanos(
                    frameData, idx);
            const auto sfToVsyncDelay =
                std::chrono::nanoseconds(expectedVsync - expectedDeadline);

            me->onChoreographer(sfToVsyncDelay);
        };

        mAChoreographer_postVsyncCallback(mChoreographer, frameCallback, this);
    } else {
        AChoreographer_frameCallback frameCallback = [](long frameTimeNanos,
                                                        void *data) {
            reinterpret_cast<ChoreographerThread *>(data)->onChoreographer(
                std::nullopt);
        };

        AChoreographer_postFrameCallbackDelayed(mChoreographer, frameCallback,
                                                this, 1);
    }
}

void ChoreographerThread::postFrameCallbacks() {
    TRACE_CALL();

    // This method is called before calling to swap buffers
    // It registers to get MAX_CALLBACKS_BEFORE_IDLE frame callbacks before
    // going idle so if app goes to idle the thread will not get further frame
    // callbacks
    std::lock_guard<std::mutex> lock(mWaitingMutex);
    if (mCallbacksBeforeIdle == 0) {
        scheduleNextFrameCallback();
    }
    mCallbacksBeforeIdle = MAX_CALLBACKS_BEFORE_IDLE;
}

void ChoreographerThread::onChoreographer(
    std::optional<std::chrono::nanoseconds> sfToVsyncDelay) {
    TRACE_CALL();

    {
        std::lock_guard<std::mutex> lock(mWaitingMutex);
        mCallbacksBeforeIdle--;

        if (mCallbacksBeforeIdle > 0) {
            scheduleNextFrameCallback();
        }
    }
    mCallback(sfToVsyncDelay);
}

}  // namespace swappy
