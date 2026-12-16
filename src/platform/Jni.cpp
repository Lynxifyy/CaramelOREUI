#include "platform/Jni.h"

#include "core/Log.h"

#if defined(__ANDROID__)

#include <atomic>

namespace caramel::platform::jni {
namespace {

std::atomic<JavaVM*> g_vm{nullptr};
thread_local bool t_attached = false;

}  // namespace

void setJavaVm(JavaVM* vm) { g_vm.store(vm); }

JavaVM* javaVm() { return g_vm.load(); }

JNIEnv* env() {
    JavaVM* vm = g_vm.load();
    if (vm == nullptr) {
        return nullptr;
    }
    JNIEnv* jni = nullptr;
    const jint status = vm->GetEnv(reinterpret_cast<void**>(&jni), JNI_VERSION_1_6);
    if (status == JNI_OK) {
        return jni;
    }
    if (status != JNI_EDETACHED) {
        return nullptr;
    }
    if (vm->AttachCurrentThread(&jni, nullptr) != JNI_OK) {
        return nullptr;
    }
    t_attached = true;
    return jni;
}

bool clearException(JNIEnv* jni, const char* where) {
    if (jni == nullptr || !jni->ExceptionCheck()) {
        return false;
    }
    jni->ExceptionDescribe();
    jni->ExceptionClear();
    log::warnf("jni", "cleared a Java exception in ", where == nullptr ? "?" : where);
    return true;
}

}  // namespace caramel::platform::jni

#endif
