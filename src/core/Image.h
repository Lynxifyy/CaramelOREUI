#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace caramel::image {

/// A window of a loaded ELF image, as `/proc/self/maps` reports it.
struct Range {
    std::uintptr_t start{};
    std::size_t size{};
    bool executable{false};
    /// Writable data is where the program stores runtime state, not literals;
    /// scanning it for strings produces binary noise that looks printable.
    bool writable{false};
};

/// Random access to an image by address. The game is read through this so the
/// scanners below can run unchanged against a file in the host tests.
class Reader {
public:
    virtual ~Reader() = default;
    virtual bool read(std::uintptr_t address, void* out, std::size_t size) const = 0;
};

/// Reads straight out of this process's address space.
class MappedReader final : public Reader {
public:
    bool read(std::uintptr_t address, void* out, std::size_t size) const override;
};

/// Reads out of a buffer that starts at @p base (a file image, in tests).
class BufferReader final : public Reader {
public:
    BufferReader(const std::uint8_t* data, std::size_t size, std::uintptr_t base)
        : data_(data), size_(size), base_(base) {}

    bool read(std::uintptr_t address, void* out, std::size_t size) const override;

private:
    const std::uint8_t* data_;
    std::size_t size_;
    std::uintptr_t base_;
};

}  // namespace caramel::image
