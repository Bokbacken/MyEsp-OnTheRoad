#pragma once

#include "game_ini.h"

namespace UiLoom {
// Starts Loom from /sdcard/otr/loom/ (experimental).
void show();
bool showLibrary(const char *game, const char *dir, const char *bootId, const GameIni::Layout *layout = nullptr);   // game.ini type=scumm, engine=<game>
bool libraryGame(const char *game);
bool specGame(const GameIni::Game &g);                                              // game.ini type=scumm with gameid=: spec is complete and valid
bool showSpec(const GameIni::Game &g, const char *dir, const char *bootId);
void showSq1Vga();                // Space Quest I VGA remake (SCI1.1) from /otr/sq1vga (experimental)
    void showSq4();                // Space Quest IV (SCI, experimental) from /otr/sq4
    void showSq5();                // Space Quest V (SCI, experimental) from /otr/sq5
    void showGoldRush();           // Gold Rush! (AGI v3) from /otr/goldrush
    void showLb1();
    void showLb2();
    void showDrb();
    void showMh1();
    void showMh2();
    void showPq3();                // Police Quest III (SCI, experimental) from /otr/pq3
    void showSq3();                  // Space Quest III (SCI0) from /otr/sq3 (experimental)
void showPq2();                  // Police Quest II (SCI0) from /otr/pq2 (experimental)
void showPq1();                  // Police Quest I (AGI) from /otr/pq1 (experimental)
void showSq2();                  // Space Quest II (AGI) from /otr/sq2 (experimental)
void showSq1();                  // Space Quest I (AGI) from /otr/sq1 (experimental)
void showZak();                  // Zak McKracken, FM Towns data in /otr/zak/enhanced (experimental)
void showIndy(int episode);     // 3 = Last Crusade, 4 = Fate of Atlantis (experimental)
void showMonkey(int episode);   // 1 = The Secret of Monkey Island, 2 = LeChucks Revenge (experimental)
// Starts Day of the Tentacle from /sdcard/otr/tentacle/ (experimental).
void showTentacle();
}
