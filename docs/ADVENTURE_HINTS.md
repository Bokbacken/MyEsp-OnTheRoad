# Adventure hints (SCUMM games)

The in-game **Menu → Hint** button shows hints for the room you are in. The
firmware only knows the room number; the hint texts come from a plain text
file you write yourself, so no game text or walkthrough is shipped.

## File

`hints.txt` in the game's folder, for example `/sdcard/otr/tentacle/hints.txt`
(UTF-8, one line per room):

```
# room|hint 1|hint 2|hint 3
12|Look around the room first.|Something here can be picked up.|Pick up the key.
```

- The first number is the room number shown in the Hint dialog ("Room 12").
- Up to 6 hints per room, separated by `|`. The player reveals them one at a
  time with **Next hint**, from vague to explicit.
- Lines starting with `#` are comments. A line is at most ~1400 characters.
- A room without a line shows "No hint for this room yet" together with its
  number, which is how you find the number to write a line for.

## Notes

- Room numbers are the engine's internal room ids and stay stable for a given
  game version; they are not story chapters, so the hint cannot know what the
  player has already done. Write tiers that are safe at any point in the room.
- Works for every SCUMM game in the firmware (Loom, DOTT, Monkey Island 1/2,
  Indy 3/4). Not verified on hardware.
