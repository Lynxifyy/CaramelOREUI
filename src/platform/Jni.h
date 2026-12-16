#pragma once

#if defined(__ANDROID__)
#include <jni.h>
#endif

namespace caramel::platform::jni {

#if defined(__ANDROID__)

/// Records the process JavaVM. Called once from the mod entry point.
void setJavaVm(JavaVM* vm);
[[nodiscard]] JavaVM* javaVm();

/// A JNIEnv for the calling thread, attaching it on first use. Returns nullptr
/// when no VM was recorded or the attach failed.
JNIEnv* env();

/// Scoped exception check: clears and reports a pending Java exception so a
/// failed JNI call never leaves the VM in an error state.
bool clearException(JNIEnv* env, const char* where);

#else

inline void setJavaVm(void*) {}
inline void* javaVm() { return nullptr; }
inline void* env() { return nullptr; }
inline bool clearException(void*, const char*) { return false; }

#endif

}  // namespace caramel::platform::jni
