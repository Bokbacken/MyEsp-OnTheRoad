// app_backup.h - copy NVS settings and the internal FFat files to the SD card and restore them
// automatically on a new or erased partition.
#pragma once

namespace AppBackup {

// Writes /sdcard/otr/backup/nvs.bin (every NVS namespace except the Wi-Fi driver's own and this
// module's marker) and /sdcard/otr/backup/ffat/ (a copy of the FFat files except events.log).
// Wi-Fi passwords are stored in clear text. Returns false if the SD card is missing or a write fails.
bool save();

// Call after the SD card and FFat are mounted and before Config::begin() / Players::begin().
// A store that carries no init marker (new partition table, erased NVS or reformatted FFat) is
// filled from the backup when one exists; the marker is then written. Existing data is never overwritten.
void restoreIfNeeded(bool sdOk);

// True when /sdcard/otr/backup/nvs.bin exists.
bool hasBackup();

}  // namespace AppBackup
