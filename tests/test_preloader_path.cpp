#include "core/PreloaderPath.h"
#include "harness.h"

using caramel::loader::isPreloaderPath;

TEST(PreloaderPathMatchesBothSonames) {
    CHECK(isPreloaderPath("libsweetloader.so"));
    CHECK(isPreloaderPath("librustyloader.so"));
}

TEST(PreloaderPathMatchesMappedPaths) {
    CHECK(isPreloaderPath(
        "/data/app/~~rN1j4Q==/org.chimeramc.client-x8d2fQ==/lib/arm64/librustyloader.so"));
    CHECK(isPreloaderPath(
        "/data/data/org.chimeramc.client/cache/mods/libsweetloader.so"));
}

TEST(PreloaderPathRejectsLookalikes) {
    CHECK(!isPreloaderPath("libsweetloader_nethernet.so"));
    CHECK(!isPreloaderPath(
        "/data/app/~~rN1j4Q==/org.chimeramc.client-x8d2fQ==/lib/arm64/libsweetloader_nethernet.so"));
    CHECK(!isPreloaderPath("libminecraftpe.so"));
    CHECK(!isPreloaderPath("libcarameloreui.so"));
    CHECK(!isPreloaderPath(""));
    CHECK(!isPreloaderPath(nullptr));
    CHECK(!isPreloaderPath("/"));
}
