#include <string>

#include "core/Memory.h"
#include "harness.h"

TEST(ModulePathMatchesTheFileItCameFrom) {
    CHECK(caramel::mem::modulePathMatches(
        "/data/user/0/org.chimeramc.client/files/minecraft_libs/abc/arm64/libminecraftpe.so",
        "libminecraftpe.so"));
    CHECK(caramel::mem::modulePathMatches(
        "/data/app/~~abc==/org.chimeramc.client-xyz==/base.apk!/lib/arm64-v8a/libminecraftpe.so",
        "libminecraftpe.so"));
    // The linker's anonymous copy of a library has no directory at all.
    CHECK(caramel::mem::modulePathMatches("/memfd:libminecraftpe.so", "libminecraftpe.so"));
    CHECK(caramel::mem::modulePathMatches("libminecraftpe.so", "libminecraftpe.so"));
}

TEST(ModulePathRejectsOtherLibraries) {
    CHECK(!caramel::mem::modulePathMatches("/system/lib64/libc.so", "libminecraftpe.so"));
    CHECK(!caramel::mem::modulePathMatches("", "libminecraftpe.so"));
    CHECK(!caramel::mem::modulePathMatches("/data/app/lib/libminecraftpe.so.bak",
                                           "libminecraftpe.so"));
    CHECK(!caramel::mem::modulePathMatches("/data/app/lib/notlibminecraftpe.so",
                                           "libminecraftpe.so"));
}

TEST(MapsLineCarriesThePermissionsAndPath) {
    const auto entry = caramel::mem::parseMapsLine(
        "7c0000000000-7c0010000000 r-xp 00000000 fd:01 1234   /system/lib64/libc.so");
    CHECK(entry.has_value());
    if (!entry) {
        return;
    }
    CHECK(entry->readable);
    CHECK(entry->executable);
    CHECK(!entry->writable);
    CHECK_EQ(entry->path, std::string("/system/lib64/libc.so"));
}

TEST(MapsLineAcceptsEveryAddressWidth) {
    // 12 hex digits is what Android prints; the parser used to take a fixed
    // eight and reject every real line, so nothing was ever found.
    for (const char* line : {
             "7c0000000000-7c0010000000 r-xp 00000000 fd:01 1234   /system/lib64/libc.so",
             "0000007c0000-0000007c1000 r-xp 00000000 fd:01 1234   /system/lib/libc.so",
         }) {
        const auto entry = caramel::mem::parseMapsLine(line);
        CHECK(entry.has_value());
        if (entry) {
            CHECK(entry->end > entry->start);
        }
    }
}

TEST(ReadableChecksTheMappingThatHoldsTheRange) {
    int value = 0;
    const auto address = reinterpret_cast<std::uintptr_t>(&value);
    CHECK(caramel::mem::readable(address, sizeof(value)));
    CHECK(!caramel::mem::readable(0, sizeof(value)));
    CHECK(!caramel::mem::readable(address, static_cast<std::size_t>(-1) / 2));
}
