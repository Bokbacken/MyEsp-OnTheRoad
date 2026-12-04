// Host test for main/fw_update_logic.h
#include "check.h"
#include "fw_update_logic.h"

using namespace FwUpdateLogic;

int main()
{
    CHECK(isNewer("0.26.69", "0.26.68"));
    CHECK(isNewer("v0.27.0", "0.26.99"));
    CHECK(isNewer("1.0.0", "0.99.99"));
    CHECK(!isNewer("0.26.68", "0.26.68"));
    CHECK(!isNewer("0.26.67", "0.26.68"));
    CHECK(!isNewer("0.26.100", "0.26.101"));
    CHECK(isNewer("0.26.100", "0.26.99"));
    CHECK(!isNewer("garbage", "0.26.68"));
    CHECK(!isNewer("0.26", "0.26.68"));
    CHECK(!isNewer(nullptr, "0.26.68"));

    const char *good = "https://github.com/Bokbacken/MyEsp-OnTheRoad/releases/download/v0.26.69/x-ota.bin";
    CHECK(trustedAssetUrl(good));
    CHECK(!trustedAssetUrl("http://github.com/Bokbacken/MyEsp-OnTheRoad/releases/download/v1/x.bin"));
    CHECK(!trustedAssetUrl("https://evil.example/Bokbacken/MyEsp-OnTheRoad/releases/download/v1/x.bin"));
    CHECK(!trustedAssetUrl("https://github.com/Bokbacken/MyEsp-OnTheRoad/releases/download/"));
    CHECK(!trustedAssetUrl("https://github.com/Bokbacken/MyEsp-OnTheRoad/releases/download/../x.bin"));
    CHECK(!trustedAssetUrl(nullptr));
    CHECK_DONE();
}
