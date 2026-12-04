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

/**
 * @defgroup swappyGL Swappy for OpenGL
 * OpenGL part of Swappy.
 * @{
 */

#pragma once

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <jni.h>
#include <stdint.h>

#include "swappy_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize Swappy, getting the required Android parameters from the
 * display subsystem via JNI.
 * @return false if Swappy failed to initialize.
 */
bool SwappyGL_init(JNIEnv *env, jobject jactivity);

/**
 * @brief Check if Swappy was successfully initialized and is not disabled by
 * the `swappy.disable` system property.
 */
bool SwappyGL_isEnabled();

/** @brief Destroy resources and stop all threads that Swappy has created. */
void SwappyGL_destroy();

/** @brief The ANativeWindow that was used to create the EGLSurface. */
bool SwappyGL_setWindow(ANativeWindow *window);

/**
 * @brief Replace calls to eglSwapBuffers with this. Swappy will wait for the
 * previous frame's buffer to be processed by the GPU before actually calling
 * eglSwapBuffers.
 * @return false if Swappy is not initialized or eglSwapBuffers failed.
 */
bool SwappyGL_swap(EGLDisplay display, EGLSurface surface);

/**
 * @brief Set the minimal swap interval, in nanoseconds. Auto mode may still
 * swap slower, but never faster.
 */
void SwappyGL_setSwapIntervalNS(uint64_t swap_ns);

/** @brief Get the refresh period value, in nanoseconds. */
uint64_t SwappyGL_getRefreshPeriodNanos();

/** @brief Get the swap interval value, in nanoseconds. */
uint64_t SwappyGL_getSwapIntervalNS();

/**
 * @brief Get the supported refresh periods of this device; with
 * out_refreshrates null, only their number.
 */
int SwappyGL_getSupportedRefreshPeriodsNS(uint64_t *out_refreshrates,
                                          int allocated_entries);

#ifdef __cplusplus
};
#endif

/** @} */
