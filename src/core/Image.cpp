#include "core/Image.h"

#include <cstring>

#include "core/Memory.h"

namespace caramel::image {

bool MappedReader::read(std::uintptr_t address, void* out, std::size_t size) const {
    return mem::read(address, out, size);
}

bool BufferReader::read(std::uintptr_t address, void* out, std::size_t size) const {
    if (address < base_) {
        return false;
    }
    const std::uintptr_t offset = address - base_;
    if (offset > size_ || size > size_ - offset) {
        return false;
    }
    std::memcpy(out, data_ + offset, size);
    return true;
}

}  // namespace caramel::image
