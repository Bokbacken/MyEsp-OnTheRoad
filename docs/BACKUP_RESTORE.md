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

## Changing the partition table

OTA cannot change the partition table, so a new layout needs one full USB flash. The first boot afterwards finds both stores unmarked and restores them from the SD card. If FFat does not mount (the moved partition can contain old unrelated bytes) and a backup exists on the SD card, it is formatted automatically before the restore. Without a backup it is never formatted automatically.

## Status

Not hardware-verified yet (v0.29.39).
