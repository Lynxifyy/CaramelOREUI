#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace caramel::rtti {

/// Best-effort Itanium RTTI class name of an object, read from the vtable's
/// typeinfo slot. Returns an empty string when the object or its typeinfo is not
/// readable; callers must treat that as "unknown", never as "not OreUI".
std::string rawTypeName(const void* object);

/// Demangles the subset of Itanium names a vtable typeinfo can hold:
/// nested names (`N6OreUI5SceneE`), `St` prefixes and template arguments.
/// Unknown constructs are preserved rather than dropped.
std::string demangle(std::string_view mangled);

/// True only when the demangled name contains @p needle. Empty names are false.
bool typeNameContains(const void* object, std::string_view needle);

/// Demangled class name, or "" when unavailable.
std::string className(const void* object);

/// Itanium-mangles a qualified class name as it appears in a vtable typeinfo:
/// `OreUI::Scene` -> `N6OreUI5SceneE`, `SceneStack` -> `10SceneStack`.
/// Returns "" for an empty or malformed input.
std::string mangle(std::string_view qualifiedName);

}  // namespace caramel::rtti
