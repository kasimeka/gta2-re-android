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

#include "SwappyCommon.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

#include "Thread.h"
#include "Trace.h"

namespace swappy {

using std::chrono::milliseconds;
using std::chrono::nanoseconds;

// NB These are only needed for C++14
constexpr nanoseconds SwappyCommon::FrameDuration::MAX_DURATION;
constexpr nanoseconds SwappyCommon::FRAME_MARGIN;
constexpr nanoseconds SwappyCommon::DURATION_ROUNDING_MARGIN;
constexpr nanoseconds SwappyCommon::REFRESH_RATE_MARGIN;
constexpr int SwappyCommon::NON_PIPELINE_PERCENT;
constexpr int SwappyCommon::FRAME_DROP_THRESHOLD;
constexpr std::chrono::nanoseconds
    SwappyCommon::FrameDurations::FRAME_DURATION_SAMPLE_SECONDS;
constexpr std::chrono::nanoseconds SwappyCommon::AUTO_SWAP_INTERVAL_THRESHOLD;

bool SwappyCommonSettings::getFromApp(JNIEnv* env, jobject jactivity,
                                      SwappyCommonSettings* out) {
    if (out == nullptr) return false;

    out->sdkVersion = getSDKVersion(env);

    jclass activityClass = env->FindClass("android/app/NativeActivity");
    jclass windowManagerClass = env->FindClass("android/view/WindowManager");
    jclass displayClass = env->FindClass("android/view/Display");

    jmethodID getWindowManager = env->GetMethodID(
        activityClass, "getWindowManager", "()Landroid/view/WindowManager;");

    jmethodID getDefaultDisplay = env->GetMethodID(
        windowManagerClass, "getDefaultDisplay", "()Landroid/view/Display;");

    jobject wm = env->CallObjectMethod(jactivity, getWindowManager);
    jobject display = env->CallObjectMethod(wm, getDefaultDisplay);

    jmethodID getRefreshRate =
        env->GetMethodID(displayClass, "getRefreshRate", "()F");

    const float refreshRateHz = env->CallFloatMethod(display, getRefreshRate);

    jmethodID getAppVsyncOffsetNanos =
        env->GetMethodID(displayClass, "getAppVsyncOffsetNanos", "()J");
    const long appVsyncOffsetNanos =
        env->CallLongMethod(display, getAppVsyncOffsetNanos);

    jmethodID getPresentationDeadlineNanos =
        env->GetMethodID(displayClass, "getPresentationDeadlineNanos", "()J");
    const long vsyncPresentationDeadlineNanos =
        env->CallLongMethod(display, getPresentationDeadlineNanos);

    const long ONE_MS_IN_NS = 1000 * 1000;
    const long ONE_S_IN_NS = ONE_MS_IN_NS * 1000;

    const long vsyncPeriodNanos =
        static_cast<long>(ONE_S_IN_NS / refreshRateHz);
    const long sfVsyncOffsetNanos =
        vsyncPeriodNanos - (vsyncPresentationDeadlineNanos - ONE_MS_IN_NS);

    using std::chrono::nanoseconds;
    out->refreshPeriod = nanoseconds(vsyncPeriodNanos);
    out->appVsyncOffset = nanoseconds(appVsyncOffsetNanos);
    out->sfVsyncOffset = nanoseconds(sfVsyncOffsetNanos);

    return true;
}

SwappyCommon::SwappyCommon(JNIEnv* env, jobject jactivity)
    : mJactivity(env->NewGlobalRef(jactivity)),
      mMeasuredSwapDuration(nanoseconds(0)),
      mAutoSwapInterval(1),
      mValid(false) {
    mLibAndroid = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
    if (mLibAndroid == nullptr) {
        return;
    }

    if (!SwappyCommonSettings::getFromApp(env, mJactivity, &mCommonSettings))
        return;

    env->GetJavaVM(&mJVM);

    if (!SwappyDisplayManager::useSwappyDisplayManager(
            mCommonSettings.sdkVersion)) {
        mANativeWindow_setFrameRate =
            reinterpret_cast<PFN_ANativeWindow_setFrameRate>(
                dlsym(mLibAndroid, "ANativeWindow_setFrameRate"));
    }

    mChoreographerFilter = std::make_unique<ChoreographerFilter>(
        mCommonSettings.refreshPeriod,
        mCommonSettings.sfVsyncOffset - mCommonSettings.appVsyncOffset,
        [this](std::optional<std::chrono::nanoseconds> sfToVsyncDelay) {
            return wakeClient(sfToVsyncDelay);
        });

    // Where SwappyDisplayManager reports refresh rate changes, the
    // choreographer does not need to.
    mChoreographerThread = std::make_unique<ChoreographerThread>(
        [this](std::optional<std::chrono::nanoseconds> sfToVsyncDelay) {
            mChoreographerFilter->onChoreographer(sfToVsyncDelay);
        },
        SwappyDisplayManager::useSwappyDisplayManager(
            mCommonSettings.sdkVersion)
            ? ChoreographerThread::RefreshRateChangedCallback()
            : [this] { onRefreshRateChanged(); });
    if (!mChoreographerThread->isInitialized()) {
        return;
    }
    mDisplayManager = std::make_unique<SwappyDisplayManager>(mJVM, jactivity);
    if (!mDisplayManager->isInitialized()) {
        mDisplayManager = nullptr;
        return;
    }

    Settings::getInstance()->addListener([this]() { onSettingsChanged(); });
    Settings::getInstance()->setDisplayTimings({mCommonSettings.refreshPeriod,
                                                mCommonSettings.appVsyncOffset,
                                                mCommonSettings.sfVsyncOffset});

    mValid = true;
}

SwappyCommon::~SwappyCommon() {
    // Remove the settings' listeners before destroying Choreographer objects
    // because the listeners may contain references to the objects
    Settings::getInstance()->removeAllListeners();
    // destroy all threads first before the other members of this class
    mChoreographerThread.reset();
    mChoreographerFilter.reset();

    Settings::reset();

    if (mJactivity != nullptr) {
        JNIEnv* env;
        mJVM->AttachCurrentThread(&env, nullptr);

        env->DeleteGlobalRef(mJactivity);
    }
}

void SwappyCommon::onRefreshRateChanged() {
    JNIEnv* env;
    mJVM->AttachCurrentThread(&env, nullptr);

    SwappyCommonSettings settings;
    if (!SwappyCommonSettings::getFromApp(env, mJactivity, &settings)) {
        return;
    }

    Settings::getInstance()->setDisplayTimings({settings.refreshPeriod,
                                                settings.appVsyncOffset,
                                                settings.sfVsyncOffset});
}

nanoseconds SwappyCommon::wakeClient(
    std::optional<std::chrono::nanoseconds> sfToVsyncDelay) {
    std::lock_guard<std::mutex> lock(mWaitingMutex);
    ++mCurrentFrame;
    // We're attempting to align with SurfaceFlinger's vsync, but it's always
    // better to be a little late than a little early (since a little early
    // could cause our frame to be picked up prematurely), so we pad by an
    // additional millisecond.
    mCurrentFrameTimestamp =
        std::chrono::steady_clock::now() + mMeasuredSwapDuration.load() + 1ms;

    mSfToVsyncDelay = sfToVsyncDelay;
    mWaitingCondition.notify_all();
    return mMeasuredSwapDuration;
}

bool SwappyCommon::waitForNextFrame(const SwapHandlers& h) {
    int lateFrames = 0;
    bool presentationTimeIsNeeded;

    const nanoseconds cpuTime =
        (mStartFrameTime.time_since_epoch().count() == 0)
            ? 0ns
            : std::chrono::steady_clock::now() - mStartFrameTime;
    mCPUTracer.endTrace();

    preWaitCallbacks();

    // if we are running slower than the threshold there is no point to sleep,
    // just let the app run as fast as it can
    if (mCommonSettings.refreshPeriod * mAutoSwapInterval <=
        AUTO_SWAP_INTERVAL_THRESHOLD) {
        waitUntilTargetFrame();

        // wait for the previous frame to be rendered
        while (!h.lastFrameIsComplete()) {
            lateFrames++;
            waitOneFrame();
        }

        mPresentationTime += lateFrames * mCommonSettings.refreshPeriod;
        presentationTimeIsNeeded = true;
    } else {
        presentationTimeIsNeeded = false;
    }

    // If last frame is not finished, return -1 for GPU time.
    const nanoseconds gpuTime =
        (h.lastFrameIsComplete()) ? h.getPrevFrameGpuTime() : -1ns;

    addFrameDuration({cpuTime, gpuTime, mCurrentFrame > mTargetFrame});

    postWaitCallbacks(cpuTime, gpuTime);

    return presentationTimeIsNeeded;
}

void SwappyCommon::updateDisplayTimings() {
    // grab a pointer to the latest supported refresh rates
    if (mDisplayManager) {
        mSupportedRefreshPeriods =
            mDisplayManager->getSupportedRefreshPeriods();
    }

    std::lock_guard<std::mutex> lock(mMutex);

    if (!mTimingSettingsNeedUpdate && !mWindowChanged) {
        return;
    }

    mTimingSettingsNeedUpdate = false;

    if (!mWindowChanged &&
        mCommonSettings.refreshPeriod == mNextTimingSettings.refreshPeriod &&
        mSwapDuration == mNextTimingSettings.swapDuration) {
        return;
    }

    mWindowChanged = false;
    mCommonSettings.refreshPeriod = mNextTimingSettings.refreshPeriod;

    const auto pipelineFrameTime =
        mFrameDurations.getAverageFrameTime().getTime(PipelineMode::On);
    const auto swapDuration =
        pipelineFrameTime != 0ns ? pipelineFrameTime : mSwapDuration;
    mAutoSwapInterval =
        calculateSwapInterval(swapDuration, mCommonSettings.refreshPeriod);
    mPipelineMode = PipelineMode::On;

    const bool swapIntervalValid =
        mNextTimingSettings.refreshPeriod * mAutoSwapInterval >=
        mNextTimingSettings.swapDuration;
    const bool swapIntervalChangedBySettings =
        mSwapDuration != mNextTimingSettings.swapDuration;

    mSwapDuration = mNextTimingSettings.swapDuration;
    if (swapIntervalChangedBySettings || !swapIntervalValid) {
        mAutoSwapInterval =
            calculateSwapInterval(mSwapDuration, mCommonSettings.refreshPeriod);
        mPipelineMode = PipelineMode::On;
        setPreferredRefreshPeriod(mSwapDuration);
    }

    if (mNextModeId == -1 && mLatestFrameRateVote == 0) {
        setPreferredRefreshPeriod(mSwapDuration);
    }

    mFrameDurations.clear();

    TRACE_INT("mSwapDuration", int(mSwapDuration.count()));
    TRACE_INT("mAutoSwapInterval", mAutoSwapInterval);
    TRACE_INT("mCommonSettings.refreshPeriod",
              mCommonSettings.refreshPeriod.count());
    TRACE_INT("mPipelineMode", static_cast<int>(mPipelineMode));
}

void SwappyCommon::onPreSwap(const SwapHandlers& h) {
    mChoreographerThread->postFrameCallbacks();

    // for non pipeline mode where both cpu and gpu work is done at the same
    // stage wait for next frame will happen after swap
    if (mPipelineMode == PipelineMode::On) {
        mPresentationTimeNeeded = waitForNextFrame(h);
    } else {
        mPresentationTimeNeeded =
            (mCommonSettings.refreshPeriod * mAutoSwapInterval <=
             AUTO_SWAP_INTERVAL_THRESHOLD);
    }

    mSwapTime = std::chrono::steady_clock::now();
    preSwapBuffersCallbacks();
}

void SwappyCommon::onPostSwap(const SwapHandlers& h) {
    postSwapBuffersCallbacks();

    updateMeasuredSwapDuration(std::chrono::steady_clock::now() - mSwapTime);

    if (mPipelineMode == PipelineMode::Off) {
        waitForNextFrame(h);
    }

    if (updateSwapInterval()) {
        swapIntervalChangedCallbacks();
        TRACE_INT("mPipelineMode", static_cast<int>(mPipelineMode));
        TRACE_INT("mAutoSwapInterval", mAutoSwapInterval);
    }

    updateDisplayTimings();

    startFrame();
}

void SwappyCommon::updateMeasuredSwapDuration(nanoseconds duration) {
    // TODO: The exponential smoothing factor here is arbitrary
    mMeasuredSwapDuration =
        (mMeasuredSwapDuration.load() * 4 / 5) + duration / 5;

    // Clamp the swap duration to half the refresh period
    //
    // We do this since the swap duration can be a bit noisy during periods such
    // as app startup, which can cause some stuttering as the smoothing catches
    // up with the actual duration. By clamping, we reduce the maximum error
    // which reduces the calibration time.
    if (mMeasuredSwapDuration.load() > (mCommonSettings.refreshPeriod / 2)) {
        mMeasuredSwapDuration.store(mCommonSettings.refreshPeriod / 2);
    }
}

nanoseconds SwappyCommon::getSwapDuration() {
    std::lock_guard<std::mutex> lock(mMutex);
    return mAutoSwapInterval * mCommonSettings.refreshPeriod;
};

void SwappyCommon::FrameDurations::add(FrameDuration frameDuration) {
    const auto now = std::chrono::steady_clock::now();
    if (mFrames.full()) {
        mFrameDurationsSum -= mFrames.front().second;
        if (mFrames.front().second.frameMiss()) {
            mMissedFrameCount--;
        }
        mFrames.pop_front();
    }
    mFrames.push_back({now, frameDuration});
    mFrameDurationsSum += frameDuration;
    if (frameDuration.frameMiss()) {
        mMissedFrameCount++;
    }

    while (mFrames.size() >= 2 &&
           now - mFrames[1].first > FRAME_DURATION_SAMPLE_SECONDS) {
        mFrameDurationsSum -= mFrames.front().second;
        if (mFrames.front().second.frameMiss()) {
            mMissedFrameCount--;
        }
        mFrames.pop_front();
    }
}

bool SwappyCommon::FrameDurations::hasEnoughSamples() const {
    return (!mFrames.empty()) && (mFrames.back().first - mFrames.front().first >
                                  FRAME_DURATION_SAMPLE_SECONDS);
}

SwappyCommon::FrameDuration SwappyCommon::FrameDurations::getAverageFrameTime()
    const {
    if (hasEnoughSamples()) {
        return mFrameDurationsSum / mFrames.size();
    }

    return {};
}

int SwappyCommon::FrameDurations::getMissedFramePercent() const {
    return round(mMissedFrameCount * 100.0f / mFrames.size());
}

void SwappyCommon::FrameDurations::clear() {
    mFrames.clear();
    mFrameDurationsSum = {};
    mMissedFrameCount = 0;
}

void SwappyCommon::addFrameDuration(FrameDuration duration) {
    std::lock_guard<std::mutex> lock(mMutex);
    mFrameDurations.add(duration);
}

bool SwappyCommon::swapSlower(const FrameDuration& averageFrameTime,
                              const nanoseconds& upperBound,
                              int newSwapInterval) {
    bool swappedSlower = false;

    const auto frameFitsUpperBound =
        averageFrameTime.getTime(PipelineMode::On) <= upperBound;
    const auto swapDurationWithinThreshold =
        mCommonSettings.refreshPeriod * mAutoSwapInterval <=
        AUTO_SWAP_INTERVAL_THRESHOLD + FRAME_MARGIN;

    // Check if turning on pipeline is not enough
    if ((mPipelineMode == PipelineMode::On || !frameFitsUpperBound) &&
        swapDurationWithinThreshold) {
        int originalAutoSwapInterval = mAutoSwapInterval;
        if (newSwapInterval > mAutoSwapInterval) {
            mAutoSwapInterval = newSwapInterval;
        } else {
            mAutoSwapInterval++;
        }
        if (mAutoSwapInterval != originalAutoSwapInterval) {
            swappedSlower = true;
        }
    }

    if (mPipelineMode == PipelineMode::Off) {
        mPipelineMode = PipelineMode::On;
    }

    return swappedSlower;
}

bool SwappyCommon::swapFaster(int newSwapInterval) {
    bool swappedFaster = false;
    int originalAutoSwapInterval = mAutoSwapInterval;
    while (newSwapInterval < mAutoSwapInterval && swapFasterCondition()) {
        mAutoSwapInterval--;
    }

    if (mAutoSwapInterval != originalAutoSwapInterval) {
        // since we changed the swap interval, we may need to turn on pipeline
        // mode
        mPipelineMode = PipelineMode::On;
        swappedFaster = true;
    }

    return swappedFaster;
}

bool SwappyCommon::updateSwapInterval() {
    std::lock_guard<std::mutex> lock(mMutex);

    if (!mFrameDurations.hasEnoughSamples()) return false;

    const auto averageFrameTime = mFrameDurations.getAverageFrameTime();
    const auto pipelineFrameTime = averageFrameTime.getTime(PipelineMode::On);
    const auto nonPipelineFrameTime =
        averageFrameTime.getTime(PipelineMode::Off);

    // calculate the new swap interval based on average frame time assume we are
    // in pipeline mode (prefer higher swap interval rather than turning off
    // pipeline mode)
    const int newSwapInterval =
        calculateSwapInterval(pipelineFrameTime, mCommonSettings.refreshPeriod);

    // Define upper and lower bounds based on the swap duration
    const nanoseconds upperBoundForThisRefresh =
        mCommonSettings.refreshPeriod * mAutoSwapInterval;
    const nanoseconds lowerBoundForThisRefresh =
        mCommonSettings.refreshPeriod * (mAutoSwapInterval - 1) - FRAME_MARGIN;

    const int missedFramesPercent = mFrameDurations.getMissedFramePercent();

    bool configChanged = false;
    const auto nonPipelinePercent = (100.f + NON_PIPELINE_PERCENT) / 100.f;

    // Make sure the frame time fits in the current config to avoid missing
    // frames
    if (missedFramesPercent > FRAME_DROP_THRESHOLD) {
        if (swapSlower(averageFrameTime, upperBoundForThisRefresh,
                       newSwapInterval))
            configChanged = true;
    }

    // So we shouldn't miss any frames with this config but maybe we can go
    // faster ? we check the pipeline frame time here as we prefer lower swap
    // interval than no pipelining
    else if (missedFramesPercent == 0 && swapFasterCondition() &&
             pipelineFrameTime < lowerBoundForThisRefresh) {
        if (swapFaster(newSwapInterval)) configChanged = true;
    }

    // If we reached to this condition it means that we fit into the boundaries.
    // However we might be in pipeline mode and we could turn it off if we still
    // fit. To be very conservative, switch to non-pipeline if frame time * 50%
    // fits
    else if (mPipelineMode == PipelineMode::On &&
             nonPipelineFrameTime * nonPipelinePercent <
                 upperBoundForThisRefresh) {
        mPipelineMode = PipelineMode::Off;
        configChanged = true;
    }

    if (configChanged) {
        mFrameDurations.clear();
    }

    setPreferredRefreshPeriod(pipelineFrameTime);

    return configChanged;
}

template <typename Tracers, typename Func>
void addToTracers(Tracers& tracers, Func func, void* userData) {
    if (func != nullptr) {
        tracers.push_back({func, userData});
    }
}

void SwappyCommon::addTracerCallbacks(const SwappyTracer& tracer) {
    addToTracers(mInjectedTracers.preWait, tracer.preWait, tracer.userData);
    addToTracers(mInjectedTracers.postWait, tracer.postWait, tracer.userData);
    addToTracers(mInjectedTracers.preSwapBuffers, tracer.preSwapBuffers,
                 tracer.userData);
    addToTracers(mInjectedTracers.postSwapBuffers, tracer.postSwapBuffers,
                 tracer.userData);
    addToTracers(mInjectedTracers.startFrame, tracer.startFrame,
                 tracer.userData);
    addToTracers(mInjectedTracers.swapIntervalChanged,
                 tracer.swapIntervalChanged, tracer.userData);
}

template <typename T, typename... Args>
void executeTracers(T& tracers, Args... args) {
    for (const auto& tracer : tracers) {
        tracer.function(tracer.userData, std::forward<Args>(args)...);
    }
}

void SwappyCommon::preSwapBuffersCallbacks() {
    executeTracers(mInjectedTracers.preSwapBuffers);
}

void SwappyCommon::postSwapBuffersCallbacks() {
    executeTracers(mInjectedTracers.postSwapBuffers,
                   (int64_t)mPresentationTime.time_since_epoch().count());
}

void SwappyCommon::preWaitCallbacks() {
    executeTracers(mInjectedTracers.preWait);
}

void SwappyCommon::postWaitCallbacks(nanoseconds cpuTime, nanoseconds gpuTime) {
    executeTracers(mInjectedTracers.postWait, cpuTime.count(), gpuTime.count());
}

void SwappyCommon::startFrameCallbacks() {
    executeTracers(mInjectedTracers.startFrame, mCurrentFrame,
                   (int64_t)mPresentationTime.time_since_epoch().count());
}

void SwappyCommon::swapIntervalChangedCallbacks() {
    executeTracers(mInjectedTracers.swapIntervalChanged);
}

void SwappyCommon::setPreferredDisplayModeId(int modeId) {
    if (!mDisplayManager || modeId < 0 || mNextModeId == modeId) {
        return;
    }

    mNextModeId = modeId;
    mDisplayManager->setPreferredDisplayModeId(modeId);
}

int SwappyCommon::calculateSwapInterval(nanoseconds frameTime,
                                        nanoseconds refreshPeriod) {
    if (frameTime < refreshPeriod) {
        return 1;
    }

    auto div_result = div(frameTime.count(), refreshPeriod.count());
    auto framesPerRefresh = div_result.quot;
    auto framesPerRefreshRemainder = div_result.rem;

    return (framesPerRefresh +
            (framesPerRefreshRemainder > REFRESH_RATE_MARGIN.count() ? 1 : 0));
}

void SwappyCommon::setPreferredRefreshPeriod(nanoseconds frameTime) {
    if (mANativeWindow_setFrameRate && mWindow) {
        auto frameRate = 1e9f / frameTime.count();

        frameRate = std::min(frameRate, 1e9f / (mSwapDuration).count());
        if (std::abs(mLatestFrameRateVote - frameRate) >
            FRAME_RATE_VOTE_MARGIN) {
            mLatestFrameRateVote = frameRate;
            mANativeWindow_setFrameRate(
                mWindow, frameRate,
                ANATIVEWINDOW_FRAME_RATE_COMPATIBILITY_DEFAULT);
        }

        TRACE_INT("preferredRefreshPeriod", (int)frameRate);
    } else {
        if (!mDisplayManager || !mSupportedRefreshPeriods) {
            return;
        }
        // Loop across all supported refresh periods to find the best refresh
        // period. Best refresh period means:
        //      Shortest swap period that can still accommodate the frame time
        //      and that has the longest refresh period possible to optimize
        //      power consumption.
        std::pair<nanoseconds, int> bestRefreshConfig;
        nanoseconds minSwapDuration = 1s;
        for (const auto& refreshConfig : *mSupportedRefreshPeriods) {
            const auto period = refreshConfig.first;
            const int swapIntervalForPeriod =
                calculateSwapInterval(frameTime, period);
            const nanoseconds swapDuration = period * swapIntervalForPeriod;

            // Don't allow swapping faster than mSwapDuration (see public
            // header)
            if (swapDuration + FRAME_MARGIN < mSwapDuration) {
                continue;
            }

            // We iterate in ascending order of refresh period, so accepting any
            // better or equal-within-margin duration here chooses the longest
            // refresh period possible.
            if (swapDuration < minSwapDuration + FRAME_MARGIN) {
                minSwapDuration = swapDuration;
                bestRefreshConfig = refreshConfig;
            }
        }

        // Switch if we have a potentially better refresh rate
        {
            TRACE_INT("preferredRefreshPeriod",
                      bestRefreshConfig.first.count());
            setPreferredDisplayModeId(bestRefreshConfig.second);
        }
    }
}

void SwappyCommon::onSettingsChanged() {
    std::lock_guard<std::mutex> lock(mMutex);

    TimingSettings timingSettings =
        TimingSettings::from(*Settings::getInstance());

    // If display timings has changed, cache the update and apply them on the
    // next frame
    if (timingSettings != mNextTimingSettings) {
        mNextTimingSettings = timingSettings;
        mTimingSettingsNeedUpdate = true;
    }
}

void SwappyCommon::startFrame() {
    TRACE_CALL();

    int32_t currentFrame;
    std::chrono::steady_clock::time_point currentFrameTimestamp;
    std::optional<std::chrono::nanoseconds> sfToVsyncDelay;
    {
        std::unique_lock<std::mutex> lock(mWaitingMutex);
        currentFrame = mCurrentFrame;
        currentFrameTimestamp = mCurrentFrameTimestamp;
        sfToVsyncDelay = mSfToVsyncDelay;
    }

    const int intervals = (mPipelineMode == PipelineMode::On) ? 2 : 1;

    mTargetFrame = currentFrame + mAutoSwapInterval;

    // If available, use the SF to Vsync delay to target the specific
    // vsync instead of guessing when the vsync is going to be
    if (sfToVsyncDelay) {
        currentFrameTimestamp += *sfToVsyncDelay -
                                 mCommonSettings.refreshPeriod / 2 -
                                 mMeasuredSwapDuration.load() - 1ms;
    }

    // We compute the target time as now
    //   + the time the buffer will be on the GPU and in the queue to the
    //   compositor (1 swap period)
    mPresentationTime =
        currentFrameTimestamp +
        (mAutoSwapInterval * intervals) * mCommonSettings.refreshPeriod;

    mStartFrameTime = std::chrono::steady_clock::now();
    mCPUTracer.startTrace();

    startFrameCallbacks();
}

void SwappyCommon::waitUntil(int32_t target) {
    TRACE_CALL();
    std::unique_lock<std::mutex> lock(mWaitingMutex);
    mWaitingCondition.wait(lock, [&]() {
        if (mCurrentFrame < target) {
            mChoreographerThread->postFrameCallbacks();
            return false;
        }
        return true;
    });
}

void SwappyCommon::waitUntilTargetFrame() { waitUntil(mTargetFrame); }

void SwappyCommon::waitOneFrame() { waitUntil(mCurrentFrame + 1); }

SdkVersion SwappyCommonSettings::getSDKVersion(JNIEnv* env) {
    const jclass buildClass = env->FindClass("android/os/Build$VERSION");
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return SdkVersion{0, 0};
    }

    const jfieldID sdkInt = env->GetStaticFieldID(buildClass, "SDK_INT", "I");
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return SdkVersion{0, 0};
    }

    const jint sdk = env->GetStaticIntField(buildClass, sdkInt);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return SdkVersion{0, 0};
    }

    const jfieldID previewSdkInt =
        env->GetStaticFieldID(buildClass, "PREVIEW_SDK_INT", "I");
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }

    jint sdkPreview = env->GetStaticIntField(buildClass, previewSdkInt);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }

    return SdkVersion{sdk, sdkPreview};
}

void SwappyCommon::setANativeWindow(ANativeWindow* window) {
    std::lock_guard<std::mutex> lock(mMutex);
    if (mWindow == window) {
        return;
    }

    if (mWindow != nullptr) {
        ANativeWindow_release(mWindow);
    }

    mWindow = window;
    if (mWindow != nullptr) {
        ANativeWindow_acquire(mWindow);
        mWindowChanged = true;
        mLatestFrameRateVote = 0;
    }
}

int SwappyCommon::getSupportedRefreshPeriodsNS(uint64_t* out_refreshrates,
                                               int allocated_entries) {
    if (mDisplayManager) {
        mSupportedRefreshPeriods =
            mDisplayManager->getSupportedRefreshPeriods();
    }

    if (!mSupportedRefreshPeriods) return 0;
    if (!out_refreshrates) return (*mSupportedRefreshPeriods).size();

    int counter = 0;
    for (const auto& pair : *mSupportedRefreshPeriods) {
        out_refreshrates[counter] = pair.first.count();
        ++counter;
    }

    return (*mSupportedRefreshPeriods).size();
}

}  // namespace swappy
