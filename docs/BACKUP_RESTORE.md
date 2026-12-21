# Backup and restore of settings

What is saved, where, and when it is restored.

## Back up

Settings > "Back up settings to SD" writes to the SD card:

- `/otr/backup/nvs.bin` - every NVS namespace except the Wi-Fi driver's own (`nvs.net80211`, `phy`) and the backup marker. This includes settings, saved Wi-Fi networks **with passwords in clear text**, calibration and clock data.
- `/otr/backup/ffat/` - the files on the internal FFat partition (player profiles and similar), except `events.log`.

Run it before flashing a firmware with a changed partition table.

## Automatic restore

At boot, after the SD card and FFat are mounted and before settings and players load:

- NVS without the `otr_bk/init` marker (new or erased NVS) is filled from `nvs.bin` if that file exists, then marked.
- FFat without the `OTRINIT.MRK` file (new, erased or reformatted partition) is filled from `/otr/backup/ffat/` if it exists, then marked.
- Existing data in a marked store is never overwritten. Without an SD card nothing is marked, so a later boot with the card can still restore.

A device running firmware older than 0.29.39 gets its markers on the first boot of the new firmware.

## Procedure for the 0.30.0 partition change (12 MB OTA slots)

1. Install v0.29.39 (still 7 MB slots) by OTA.
2. Settings > "Back up settings to SD"; check that `/otr/backup/nvs.bin` exists on the card. Keep the card in the device.
3. Flash v0.30.0 over USB as a full image (all partitions, including the partition table, bootloader and app) with the ESP Tool web page at 115200 baud (higher rates are not stable on Windows). Use the merged image and set its flash address to `0x0` (not `0x10000`, which is for the app-only binary). OTA cannot change the partition table.
4. First boot: settings, Wi-Fi networks and FFat files are restored from the SD card automatically.

## Changing the partition table

OTA cannot change the partition table, so a new layout needs one full USB flash. The first boot afterwards finds both stores unmarked and restores them from the SD card. If FFat does not mount (the moved partition can contain old unrelated bytes) and a backup exists on the SD card, it is formatted automatically before the restore. Without a backup it is never formatted automatically.

## Status

Owner-confirmed on the P4 4.3" board: backup in v0.29.39 (NVS 56 entries, FFat ok), then a USB flash of v0.30.0 with the new table restored Wi-Fi and the settings the owner checked automatically. Not every setting and FFat file was individually compared.
