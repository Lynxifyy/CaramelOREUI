#include "core/Rtti.h"

#include <cstring>
#include <string>
#include <vector>

#include "core/Memory.h"

namespace caramel::rtti {
namespace {

constexpr std::size_t kMaxTypeName = 512;

class Demangler {
public:
    explicit Demangler(std::string_view text) : text_(text) {}

    std::string run() {
        std::string out;
        parse(out, false);
        return out;
    }

private:
    bool parse(std::string& out, bool nested) {
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (c == 'E') {
                ++pos_;
                return nested;
            }
            if (c == 'N') {
                ++pos_;
                bool first = true;
                while (pos_ < text_.size() && text_[pos_] != 'E') {
                    if (!first) {
                        out += "::";
                    }
                    first = false;
                    if (!component(out)) {
                        return false;
                    }
                }
                if (pos_ < text_.size()) {
                    ++pos_;
                }
                return true;
            }
            if (c == 'S' && pos_ + 1 < text_.size() && text_[pos_ + 1] == 't') {
                pos_ += 2;
                out += "std::";
                continue;
            }
            if (c >= '0' && c <= '9') {
                if (!component(out)) {
                    return false;
                }
                continue;
            }
            out.push_back(c);
            ++pos_;
        }
        return !nested;
    }

    bool component(std::string& out) {
        const std::size_t start = pos_;
        std::size_t length = 0;
        while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
            length = length * 10 + static_cast<std::size_t>(text_[pos_] - '0');
            ++pos_;
        }
        if (pos_ == start) {
            return false;
        }
        if (pos_ + length > text_.size()) {
            out.append(text_.substr(start));
            pos_ = text_.size();
            return false;
        }
        out.append(text_.substr(pos_, length));
        pos_ += length;
        if (pos_ < text_.size() && text_[pos_] == 'I') {
            templateArguments(out);
        }
        return true;
    }

    void templateArguments(std::string& out) {
        out.push_back('<');
        ++pos_;  // 'I'
        int depth = 1;
        bool first = true;
        while (pos_ < text_.size() && depth > 0) {
            const char c = text_[pos_];
            if (c == 'I') {
                ++depth;
                out.push_back(c);
                ++pos_;
            } else if (c == 'E') {
                --depth;
                ++pos_;
                if (depth > 0) out.push_back(c);
            } else if (c >= '0' && c <= '9') {
                if (!first) out.push_back(',');
                component(out);
            } else {
                out.push_back(c);
                ++pos_;
            }
            first = false;
        }
        out.push_back('>');
    }

    std::string_view text_;
    std::size_t pos_{0};
};

}  // namespace

std::string rawTypeName(const void* object) {
    if (object == nullptr) {
        return {};
    }
    std::uintptr_t vtable = 0;
    if (!mem::read(reinterpret_cast<std::uintptr_t>(object), &vtable, sizeof(vtable)) ||
        vtable == 0) {
        return {};
    }
    std::uintptr_t typeInfo = 0;
    if (!mem::read(vtable - sizeof(std::uintptr_t), &typeInfo, sizeof(typeInfo)) ||
        typeInfo == 0) {
        return {};
    }
    std::uintptr_t namePointer = 0;
    if (!mem::read(typeInfo + sizeof(std::uintptr_t), &namePointer, sizeof(namePointer)) ||
        namePointer == 0) {
        return {};
    }
    char buffer[kMaxTypeName]{};
    if (!mem::read(namePointer, buffer, kMaxTypeName - 1)) {
        return {};
    }
    buffer[kMaxTypeName - 1] = '\0';
    return std::string(buffer);
}

std::string demangle(std::string_view mangled) {
    if (mangled.empty()) {
        return {};
    }
    if (mangled.front() != 'N' && mangled.front() != 'S' &&
        (mangled.front() < '0' || mangled.front() > '9')) {
        return std::string(mangled);
    }
    Demangler demangler(mangled);
    std::string out = demangler.run();
    return out.empty() ? std::string(mangled) : out;
}

bool typeNameContains(const void* object, std::string_view needle) {
    const std::string name = className(object);
    return !name.empty() && name.find(needle) != std::string::npos;
}

std::string className(const void* object) {
    const std::string raw = rawTypeName(object);
    if (raw.empty()) {
        return {};
    }
    return demangle(raw);
}

std::string mangle(std::string_view qualifiedName) {
    if (qualifiedName.empty()) {
        return {};
    }
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    while (start <= qualifiedName.size()) {
        const std::size_t end = qualifiedName.find("::", start);
        const std::size_t stop = end == std::string_view::npos ? qualifiedName.size() : end;
        const auto part = qualifiedName.substr(start, stop - start);
        if (part.empty()) {
            return {};
        }
        parts.push_back(part);
        if (end == std::string_view::npos) break;
        start = end + 2;
    }
    std::string out;
    if (parts.size() > 1) {
        out.push_back('N');
    }
    for (const auto part : parts) {
        out += std::to_string(part.size());
        out.append(part);
    }
    if (parts.size() > 1) {
        out.push_back('E');
    }
    return out;
}

}  // namespace caramel::rtti
