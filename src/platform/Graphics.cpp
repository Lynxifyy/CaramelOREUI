#include "platform/Graphics.h"

#include "core/Log.h"

#if defined(__ANDROID__)
#include <jni.h>

#include <android/bitmap.h>

#include <GLES3/gl3.h>
#include <vector>

#include "platform/Jni.h"
#endif

namespace caramel::platform {

#if defined(__ANDROID__)

std::uintptr_t createTextureFromImage(const void* data, std::size_t size) {
    if (data == nullptr || size == 0) {
        return 0;
    }
    JNIEnv* env = jni::env();
    if (env == nullptr) {
        return 0;
    }
    jbyteArray array = env->NewByteArray(static_cast<jsize>(size));
    if (array == nullptr) {
        return 0;
    }
    env->SetByteArrayRegion(array, 0, static_cast<jsize>(size),
                            static_cast<const jbyte*>(data));

    jclass factory = env->FindClass("android/graphics/BitmapFactory");
    if (factory == nullptr) {
        env->DeleteLocalRef(array);
        return 0;
    }
    jmethodID decode = env->GetStaticMethodID(
        factory, "decodeByteArray", "([BII)Landroid/graphics/Bitmap;");
    jobject bitmap = nullptr;
    if (decode != nullptr) {
        bitmap = env->CallStaticObjectMethod(factory, decode, array, 0,
                                             static_cast<jint>(size));
    }
    env->DeleteLocalRef(array);
    env->DeleteLocalRef(factory);
    if (bitmap == nullptr || env->ExceptionCheck()) {
        env->ExceptionClear();
        return 0;
    }

    AndroidBitmapInfo info{};
    if (AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
        info.format != ANDROID_BITMAP_FORMAT_RGBA_8888) {
        env->DeleteLocalRef(bitmap);
        return 0;
    }
    void* pixels = nullptr;
    if (AndroidBitmap_lockPixels(env, bitmap, &pixels) != ANDROID_BITMAP_RESULT_SUCCESS) {
        env->DeleteLocalRef(bitmap);
        return 0;
    }

    GLuint texture = 0;
    glGenTextures(1, &texture);
    if (texture != 0) {
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, static_cast<GLsizei>(info.width),
                     static_cast<GLsizei>(info.height), 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    }
    AndroidBitmap_unlockPixels(env, bitmap);
    env->DeleteLocalRef(bitmap);
    return static_cast<std::uintptr_t>(texture);
}

void destroyTexture(std::uintptr_t texture) {
    if (texture == 0) {
        return;
    }
    const GLuint id = static_cast<GLuint>(texture);
    glDeleteTextures(1, &id);
}

#else

std::uintptr_t createTextureFromImage(const void* data, std::size_t size) {
    (void)data;
    (void)size;
    return 0;
}

void destroyTexture(std::uintptr_t texture) { (void)texture; }

#endif

}  // namespace caramel::platform
