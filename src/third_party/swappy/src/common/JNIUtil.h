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

#include <android/log.h>
#include <jni.h>

namespace gamesdk {

// Loads the class through the activity's class loader, which sees the app's
// own classes, and registers the native methods on it.
static jclass loadClass(JNIEnv* env, jobject activity, const char* name,
                        JNINativeMethod* nativeMethods,
                        size_t nativeMethodsSize) {
  if (!env || !activity || !name) {
    return nullptr;
  }
  jclass activityClass = env->GetObjectClass(activity);
  jclass classLoaderClass = env->FindClass("java/lang/ClassLoader");
  jmethodID getClassLoader = env->GetMethodID(activityClass, "getClassLoader",
                                              "()Ljava/lang/ClassLoader;");
  jobject classLoaderObj = env->CallObjectMethod(activity, getClassLoader);
  jmethodID loadClass = env->GetMethodID(
      classLoaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
  jstring className = env->NewStringUTF(name);
  jclass targetClass = static_cast<jclass>(
      env->CallObjectMethod(classLoaderObj, loadClass, className));
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "Couldn't find class %s",
                        name);
  } else {
    env->RegisterNatives(targetClass, nativeMethods, nativeMethodsSize);
  }
  env->DeleteLocalRef(className);
  return targetClass;
}

}  // namespace gamesdk
