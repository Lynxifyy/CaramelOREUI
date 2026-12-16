#pragma once

#include <cstddef>
#include <cstdint>

namespace caramel::platform {

/// Decodes a JPEG/PNG and uploads it as a GL texture. Returns 0 when the image
/// cannot be decoded or no GL context is current.
///
/// Decoding goes through Android's own BitmapFactory over JNI: the game already
/// ships a JPEG decoder, so the mod does not need to vendor one.
std::uintptr_t createTextureFromImage(const void* data, std::size_t size);
void destroyTexture(std::uintptr_t texture);

}  // namespace caramel::platform
