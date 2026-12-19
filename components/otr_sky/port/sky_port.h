#pragma once
// Internal glue between the OSystem shim (sky_osystem.cpp) and the engine runner (sky_runner.cpp).
#include <stddef.h>
#include <stdint.h>

namespace Audio { class Mixer; }

namespace OtrSkyPort {

Audio::Mixer *createMixer();                         // sky_audio.cpp: PCM mixer fed to the board output
void destroyMixer(Audio::Mixer *m);

struct Input {
    int x = 0, y = 0;
    int clicks[4] = {0, 0, 0, 0};  // Sky button codes: 1 = right, 2 = left
    int clickCount = 0;
};

extern volatile bool g_quit;  // set by stop(); the engine loop and ScummVM wait loops observe it

bool sharedInit();                                   // allocate the shared frame (PSRAM) and lock
void sharedFree();
void setBaseDir(const char *dir);
const char *baseDir();
void publish(const uint8_t *pixels, const uint8_t *palette);
void resetShared();                                  // clear frame, input and held state
void takeInput(Input &out);                          // pointer position + queued clicks since last call
[[noreturn]] void failTask(const char *why);         // marks the run failed and ends the calling task
void publishCursor(const uint8_t *px, int w, int h, int hotX, int hotY, uint8_t key);  // null px = no cursor
void setCursorVisible(bool visible);
bool takeRequest(int &kind, int &slot);                // kind 1 = save, 2 = load (slot -1 = new game); false when none
void finishRequest(int result);
bool slotFile(int slot, char *out, size_t cap);
const char *saveDir();
int takeKey();   // next queued ASCII key, 0 when none (paced ~120 ms apart)
bool takeSkipLine();                                   // true once per skipLine() request
bool fastMode();
int sfxVolume();                                     // 0..100
int speechVolume();                                  // 0..100
int musicVolume();                                   // 0..100
void musicRender(int32_t *acc, int n, int gainQ8);   // sky_music.cpp: runs the 50 Hz music poll and renders the synth
void midiSend(uint8_t st, uint8_t d1, uint8_t d2);    // sky_music.cpp: raw MIDI to the attached synth (takes the music lock)
void midiReset();
bool subtitles();
bool paused();
int buttonState();                                   // bit 0 left, bit 1 right (finger down / long press)

// ScummVM translation units never include FreeRTOS/ESP-IDF headers; they come through here.
uint32_t nowMs();
void sleepMs(uint32_t ms);
void logLine(int level, const char *text);          // 0 = info, 1 = warning, 2 = error
void markRunning();                                  // called by the runner once the game world is built
void runEngine();                                    // sky_runner.cpp: blocks until quit or end of game

}  // namespace OtrSkyPort
