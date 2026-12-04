// fw_update.h - checks GitHub Releases for a newer firmware for this board and offers to install it.
//
// Once per boot (after Wi-Fi connects) update.json from the latest published release is fetched.
// A newer version for this board raises a prompt; installing streams the release OTA asset through
// MyOta (progress overlay = UiOta). Nothing is installed without the user's confirmation.
#pragma once

namespace FwUpdate {

// Starts the background check and the prompt timer. Call once from the UI task after the UI exists.
void begin();

}  // namespace FwUpdate
