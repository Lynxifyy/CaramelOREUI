#include "platform/Android.h"

#include "core/Log.h"
#include "platform/Jni.h"

#if defined(__ANDROID__)

namespace caramel::platform {
namespace {

constexpr std::string_view kTag = "android";

/// The activity is looked up once and kept: `ActivityThread.mActivities` is a
/// hidden API, so the fewer times it is touched the better.
jobject g_activity = nullptr;
jmethodID g_dispatchKeyEvent = nullptr;

jobject currentActivity(JNIEnv* env) {
    if (g_activity != nullptr) {
        return g_activity;
    }
    jclass threadClass = env->FindClass("android/app/ActivityThread");
    if (threadClass == nullptr) {
        jni::clearException(env, "find ActivityThread");
        return nullptr;
    }
    jmethodID current = env->GetStaticMethodID(threadClass, "currentActivityThread",
                                               "()Landroid/app/ActivityThread;");
    jobject thread = current != nullptr ? env->CallStaticObjectMethod(threadClass, current)
                                        : nullptr;
    env->DeleteLocalRef(threadClass);
    if (thread == nullptr || jni::clearException(env, "currentActivityThread")) {
        return nullptr;
    }

    jfieldID activitiesField =
        env->GetFieldID(env->GetObjectClass(thread), "mActivities", "Landroid/util/ArrayMap;");
    jobject activities =
        activitiesField != nullptr ? env->GetObjectField(thread, activitiesField) : nullptr;
    if (activities == nullptr) {
        jni::clearException(env, "mActivities");
        env->DeleteLocalRef(thread);
        return nullptr;
    }

    jclass mapClass = env->FindClass("android/util/ArrayMap");
    jmethodID sizeMethod = mapClass != nullptr ? env->GetMethodID(mapClass, "size", "()I") : nullptr;
    jmethodID valueAt = mapClass != nullptr ? env->GetMethodID(mapClass, "valueAt", "(I)Ljava/lang/Object;")
                                            : nullptr;
    jobject activity = nullptr;
    if (sizeMethod != nullptr && valueAt != nullptr) {
        const jint count = env->CallIntMethod(activities, sizeMethod);
        for (jint i = 0; i < count && activity == nullptr; ++i) {
            jobject record = env->CallObjectMethod(activities, valueAt, i);
            if (record == nullptr) {
                continue;
            }
            jfieldID activityField = env->GetFieldID(env->GetObjectClass(record), "activity",
                                                     "Landroid/app/Activity;");
            if (activityField != nullptr) {
                jobject candidate = env->GetObjectField(record, activityField);
                if (candidate != nullptr) {
                    activity = env->NewGlobalRef(candidate);
                    env->DeleteLocalRef(candidate);
                }
            }
            env->DeleteLocalRef(record);
        }
    }
    jni::clearException(env, "activity lookup");
    if (mapClass != nullptr) env->DeleteLocalRef(mapClass);
    env->DeleteLocalRef(activities);
    env->DeleteLocalRef(thread);
    g_activity = activity;
    return activity;
}

}  // namespace

bool AndroidActions::available() { return jni::env() != nullptr; }

bool AndroidActions::sendBackKey() {
    JNIEnv* env = jni::env();
    if (env == nullptr) {
        return false;
    }
    jobject activity = currentActivity(env);
    if (activity == nullptr) {
        log::warn(kTag, "no activity found, cannot send BACK");
        return false;
    }
    jclass activityClass = env->GetObjectClass(activity);
    if (g_dispatchKeyEvent == nullptr) {
        g_dispatchKeyEvent =
            env->GetMethodID(activityClass, "dispatchKeyEvent", "(Landroid/view/KeyEvent;)Z");
    }
    jclass keyEventClass = env->FindClass("android/view/KeyEvent");
    jmethodID constructor = keyEventClass != nullptr
                                ? env->GetMethodID(keyEventClass, "<init>", "(II)V")
                                : nullptr;
    bool sent = false;
    if (g_dispatchKeyEvent != nullptr && constructor != nullptr) {
        // SDL's Android backend only enqueues the event, so calling this off the
        // UI thread is safe; the game reads it on its own thread.
        for (int action : {0, 1}) {  // ACTION_DOWN, ACTION_UP
            jobject event = env->NewObject(keyEventClass, constructor, action, 4);  // KEYCODE_BACK
            if (event == nullptr) {
                break;
            }
            env->CallBooleanMethod(activity, g_dispatchKeyEvent, event);
            env->DeleteLocalRef(event);
            sent = !jni::clearException(env, "dispatchKeyEvent");
        }
    } else {
        jni::clearException(env, "KeyEvent setup");
    }
    if (keyEventClass != nullptr) env->DeleteLocalRef(keyEventClass);
    env->DeleteLocalRef(activityClass);
    return sent;
}

std::string AndroidActions::filesDirectory() {
    JNIEnv* env = jni::env();
    if (env == nullptr) {
        return {};
    }
    jobject activity = currentActivity(env);
    if (activity == nullptr) {
        return {};
    }
    jclass activityClass = env->GetObjectClass(activity);
    jmethodID getFilesDir = env->GetMethodID(activityClass, "getFilesDir", "()Ljava/io/File;");
    std::string result;
    if (getFilesDir != nullptr) {
        jobject file = env->CallObjectMethod(activity, getFilesDir);
        if (file != nullptr && !jni::clearException(env, "getFilesDir")) {
            jclass fileClass = env->GetObjectClass(file);
            jmethodID getPath = env->GetMethodID(fileClass, "getAbsolutePath",
                                                 "()Ljava/lang/String;");
            if (getPath != nullptr) {
                auto path = static_cast<jstring>(env->CallObjectMethod(file, getPath));
                if (path != nullptr && !jni::clearException(env, "getAbsolutePath")) {
                    const char* chars = env->GetStringUTFChars(path, nullptr);
                    if (chars != nullptr) {
                        result = chars;
                        env->ReleaseStringUTFChars(path, chars);
                    }
                    env->DeleteLocalRef(path);
                }
            }
            env->DeleteLocalRef(fileClass);
            env->DeleteLocalRef(file);
        }
    }
    env->DeleteLocalRef(activityClass);
    return result;
}

}  // namespace caramel::platform

#else

namespace caramel::platform {

bool AndroidActions::available() { return false; }
bool AndroidActions::sendBackKey() { return false; }
std::string AndroidActions::filesDirectory() { return {}; }

}  // namespace caramel::platform

#endif
