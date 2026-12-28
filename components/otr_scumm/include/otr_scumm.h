#pragma once
// LucasArts SCUMM games (ScummVM engines/scumm, GPL-2+) on the shared headless engine plumbing of otr_sky.
// Frame, cursor, pointer, pause, save-directory and stop() are the OtrSky functions.

namespace OtrScumm {

// Starts Loom (v4 CD layout: 000.LFL, 901..904.LFL, DISK01.LEC) from dataDir. False when files are missing.
bool startLoom(const char *dataDir);

// Starts Day of the Tentacle (v6: TENTACLE.000/.001) from dataDir. Music needs a SoundFont, speech is monster.sof.
bool startTentacle(const char *dataDir);

// Starts The Secret of Monkey Island (episode 1, MONKEY.000/.001 with CD tracks) or LeChuck's Revenge (episode 2, MONKEY2.000/.001).
// Both are SCUMM v5; episode 2 plays iMUSE music through the SoundFont synth.
bool startMonkey(int episode, const char *dataDir);
bool startAgi(int game, const char *dataDir);                  // Space Quest I (game 1) or II (game 2) (AGI v2: LOGDIR, VOL.0, ...); keys 17..20 are the arrows
bool startSci(int game, const char *dataDir);                  // SCI0/SCI1 games from resource.map (game 1 = Police Quest 2, 2 = Space Quest 3); keys as startAgi
bool startZak(const char *dataDir);                  // Zak McKracken, FM Towns data (experimental)
bool startIndy(int episode, const char *dataDir);   // 3 = Last Crusade (VGA), 4 = Fate of Atlantis

// Data-driven SCUMM game (v3-v6) described by game.ini instead of compiled-in code; see docs/GAME_LIBRARY.md.
struct Spec {
    char gameId[24] = "";     // loom zak indy3 indy4 maniac monkey monkey2 monkey_ega monkey_vga tentacle (selects the ScummVM game id)
    int version = 0;          // SCUMM engine 3, 4, 5 or 6
    char pattern[32] = "";    // data file name pattern, e.g. "%02d.LFL" or "monkey.%03d"
    char index[16] = "";      // disknum | roomnum | roomnumsteam | disknumsteam
    char features[96] = "";   // comma list: old256 few_locals use_key audiotracks small_header old_bundle 16color
    char platform[12] = "";   // dos (default) | windows
    char music[12] = "";      // none (default) | soundfont (MIDI through the SoundFont synth)
    char files[160] = "";     // comma list of files that must exist before the engine starts
    char variant[16] = "";    // ScummVM variant string, e.g. "Steam"
};
// False if the spec is not usable (unknown game id/index/feature, bad version) or the files are missing.
bool startSpec(const Spec &spec, const char *dataDir);
bool specValid(const Spec &spec);

int currentRoom();   // Room number of the running game, -1 when none

}  // namespace OtrScumm
