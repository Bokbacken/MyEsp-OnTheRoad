// DOS/BIOS/VGA/OPL/mouse emulation on top of otr_x86 (host-call stubs, no real DOS).
#pragma once
#include "otr_opt.h"
#include "otr_x86.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace otr_dos {

class Dos : public otr_x86::Bus {
public:
    static constexpr uint32_t kMemSize = otr_x86::Cpu::kMemSize;
    static constexpr uint32_t kPlaneBytes = 4 * 0x10000;
    static constexpr uint32_t kTotalSize = kMemSize + kPlaneBytes;

    Dos();
    ~Dos() override;

    // mem must point to kTotalSize bytes (caller-owned): 1 MB of real-mode memory followed by the four VGA planes.
    void init(uint8_t* mem, const char* rootDir);
    // Loads an .EXE or .COM (name relative to root, DOS or host separators) and prepares the CPU.
    bool load(const char* name, const char* cmdTail = "") { parents_.clear(); return loadImpl(name, cmdTail, false); }
    // Runs for roughly 'instr' instructions of emulated time. Returns false once the program ended or faulted.
    bool run(int instr);

    // Diagnostics sink. Called with complete lines; null disables logging.
    void (*logCb)(void* user, const char* line) = nullptr;
    void* logUser = nullptr;
    int logLevel = 0;   // 0 off, 1 basic (errors), 2 debug (everything)

    // Optional audio sinks.
    void (*oplCb)(void* user, uint8_t reg, uint8_t val) = nullptr;
    void (*speakerCb)(void* user, uint32_t hz) = nullptr;  // 0 = off
    // Sound Blaster PCM: mono signed 16-bit samples produced in emulated time at rate Hz (n per call).
    void (*pcmCb)(void* user, const int16_t* s, int n, uint32_t rate) = nullptr;
    void* soundUser = nullptr;
    uint32_t sbIrqCount = 0, sbSamples = 0;   // diagnostics

    // Input.
    void key(uint8_t scancode, uint8_t ascii, bool down);
    void mouse(int x, int y, int buttons);  // x/y in the current video mode's pixels

    // Video state.
    uint8_t videoMode = 3;
    uint8_t pal[256][3] = {{0}};  // 6-bit DAC values
    bool paletteDirty = false;
    uint16_t crtcStart() const { return (uint16_t)((vgaRegs_[2][0x0C] << 8) | vgaRegs_[2][0x0D]); }
    int penPan() const { return ac_[0x13] & 7; }
    std::vector<TickWaitLoop> tickLoops;   // BIOS tick delays (.opt tick-wait-loop)
    std::vector<CounterWaitLoop> counterLoops;   // game-timer delays (.opt counter-wait-loop)
    std::vector<WaitFlagLoop> waitLoops;   // timer wait loops skipped in emulated time (.opt patterns, game.ini fix=idle)
    bool honorCgaPorts = false;   // CGA modes: ports 3D8/3D9 set the palette/background (game.ini fix=cgaports)
    bool egaFull64 = false;       // EGA modes: fill DAC 0-63 with the full 6-bit EGA colour set (game.ini fix=ega64)
    bool blasterEnv = true;       // advertise a Sound Blaster through BLASTER= in the environment (game.ini fix=noblaster turns it off)
    bool honorPageSelect = true;  // INT 10h AH=05 moves the display start; off = ignored (the hidden page is then sometimes shown)
    uint32_t startWrites = 0;   // CRTC start-address register writes (page flips), diagnostics only
    uint32_t vrPolls = 0;   // reads of port 3DA (retrace polling), diagnostics
    uint32_t frameEvt = 0;   // bumped when the game reaches vertical retrace or flips the CRTC start address: a finished frame
    uint32_t vgaGen = 0;   // bumped on every planar VRAM write, lets the port skip unchanged frames
    uint16_t width() const { return videoMode == 0x13 || videoMode == 4 || videoMode == 5 ? 320 : 640; }
    uint16_t height() const { return modeX_ ? modeXHeight() : cpu.vgaPlanar ? planarHeight() : videoMode == 0x13 || cgaMode() ? 200 : 480; }
    uint16_t planarHeight() const;
    const uint8_t* vram() const { return cpu.mem + 0xA0000; }
    // Mode 12h (640x480x16 planar): returns the DAC index of a pixel, honouring the attribute palette and CRTC start.
    uint8_t planarPixel(int x, int y) const;
    // Writes planarHeight() rows of 640 DAC indices (0..63, look up in pal) at the given pitch.
    // Draws the planar screen into out. With seen (80 words per row) only 8-pixel groups whose four plane bytes changed
    // are redrawn, unless full; yMin/yMax return the changed row range (yMin > yMax when nothing changed).
    void renderPlanar(uint8_t* out, size_t pitch, uint32_t* seen = nullptr, bool full = true, int* yMin = nullptr, int* yMax = nullptr, bool ignoreDirty = false) const;
    // ignoreDirty: compare every group against 'seen' instead of trusting the change map (needed after the display start address moved).
    // Changes whenever the planar picture needs a full redraw (display start, line compare, height, colour map).
    uint32_t planarKey() const;
    // The fields planarKey() hashes: start, line compare, height, mode, pan, offset, palette hash.
    static constexpr int kKeyParts = 7;
    void planarParts(uint32_t p[kKeyParts]) const;
    // With two alternating render buffers each buffer must also see the changes the other one already consumed:
    // read the pending map before rendering and merge the other buffer's consumed map back in.
    // Read and clear the per-1K-block VGA access counters (reads, writes; 64 entries each).
    void heatTake(uint32_t rd[64], uint32_t wr[64]) { memcpy(rd, heatRd_, sizeof(heatRd_)); memcpy(wr, heatWr_, sizeof(heatWr_)); memset(heatRd_, 0, sizeof(heatRd_)); memset(heatWr_, 0, sizeof(heatWr_)); }
    void dirtyRead(uint32_t out[32]) const { memcpy(out, dirty_, sizeof(dirty_)); }
    void dirtyMerge(const uint32_t in[32]) const { for (int i = 0; i < 32; i++) dirty_[i] |= in[i]; }
    bool planar() const { return cpu.vgaPlanar; }

    // Mode X: mode 13h with chain-4 switched off by the game (sequencer register 04h), 256 colours in four planes.
    bool modeX() const { return modeX_; }
    // One-line interrupt/timer snapshot (vectors 08/09/1C, PIT divisor, IF, pending IRQs, DS:2B60) for hang diagnostics.
    void stateLine(char* buf, size_t n) const;
    void dumpPanel();
    uint16_t modeXHeight() const;   // rows, from the CRTC vertical timing and the scan-line doubling
    void renderModeX(uint8_t* out, size_t pitch) const;   // modeXHeight() rows of 640 DAC indices (pixels doubled)
    // CGA graphics modes 04h/05h (320x200, 4 colours) and 06h (640x200, 2 colours) in B800:0000, two interlaced banks.
    bool cgaMode() const { return videoMode >= 4 && videoMode <= 6; }
    void renderCga(uint8_t* out, size_t pitch) const;   // 200 rows of 640 indices 0..15 (EGA colour order)

    // Text modes 00-03 and 07: 80x25 (40x25 for 00/01) cells in B800:0000 (B000:0000 for 07), drawn with the 8x16 font.
    bool textMode() const { return videoMode <= 3 || videoMode == 7; }
    int textCols() const { return videoMode <= 1 ? 40 : 80; }
    const uint8_t* textMem() const { return cpu.mem + (videoMode == 7 ? 0xB0000 : 0xB8000); }
    // Draws the 25 text rows as 640x400 indices 0..15 (EGA colour order) at the given pitch.
    void renderText(uint8_t* out, size_t pitch) const;

    bool finished = false;
    int exitCode = 0;
    uint64_t instrCount = 0;
    uint32_t spinSkips = 0, spinInstr = 0;   // Cosmo frame-limiter spin skips and the instructions they stood for
    uint32_t vgaRdCount = 0;   // planar reads, for the Tim profiling log
    uint32_t ips = 3000000;   // emulated instructions per second (drives timers)

    otr_x86::Cpu cpu;

    // Bus.
    uint8_t in8(uint16_t port) override;
    void out8(uint16_t port, uint8_t v) override;
    void hle(otr_x86::Cpu& c, uint8_t n) override;
    void hleRun(otr_x86::Cpu& c, uint8_t n);
    // Profiling: cycles spent in host-handled interrupts (per INT number, and per INT 21h function).
    uint64_t hleCyc[256] = {0}, dosCyc[256] = {0};
    uint32_t hleCnt[256] = {0}, dosCnt[256] = {0};
    uint8_t vgaRd(uint32_t a) override;
    void vgaWr(uint32_t a, uint8_t v) override;
    bool vgaCopy(uint32_t da, uint32_t sa, uint32_t n) override;
    bool vgaFill(uint32_t da, uint32_t n, uint8_t v) override;

private:
    struct Block { uint16_t seg, paras; bool used; uint16_t owner = 0; };
    // A parent program suspended by INT 21h/4Bh while its child runs.
    struct Parent { uint16_t r[8], s[4], ip, fl, psp, dtaSeg, dtaOff; std::string name; };
    std::vector<Parent> parents_;
    bool loadImpl(const char* name, const char* cmdTail, bool child);
    void restoreParent(bool freeChild);
    struct Handle { FILE* f = nullptr; bool dev = false; bool ro = false; std::string key; };
    // Read-only files kept open after INT 21h/3Eh so a re-open (Tim does this constantly) skips the slow FAT open.
    struct CachedFile { std::string key; FILE* f; };
    std::vector<CachedFile> fileCache_;
    void flushFileCache();

    std::string root_;
    std::string cwd_;           // DOS-relative directory, no drive, no leading/trailing slash
    std::vector<Block> blocks_;
    Handle h_[32];
    uint16_t psp_ = 0;
    uint16_t dtaSeg_ = 0, dtaOff_ = 0x80;
    std::string progName_;

    // timers / ports
    uint32_t pitDiv_[3] = {0, 0, 0};
    uint8_t pitLatchHi_[3] = {0, 0, 0};
    bool pitHiNext_[3] = {false, false, false};
    uint8_t pitAccess_[3] = {3, 3, 3};
    uint64_t pitNext_ = 0;      // instr count of next IRQ0
    uint64_t lastPitInstr_ = 0;
    uint64_t biosTickAcc_ = 0;  // PIT counts accumulated toward the 18.2 Hz BIOS tick
    uint8_t port61_ = 0;
    uint8_t scancode_ = 0;
    std::vector<uint8_t> scanQ_;  // scancodes waiting behind the one on port 60h (an IRQ1 handler sees one per interrupt)
    uint8_t shiftFlags_ = 0;      // BIOS shift state (0040:0017): 1 RShift, 2 LShift, 4 Ctrl, 8 Alt
    uint32_t port60Reads_ = 0;
    uint32_t irq1Raised_ = 0;
    bool kbdDefer_ = false;       // next queued scancode waits for the handler's EOI (a real PIC blocks IRQ1 until then)
    uint64_t kbdDeferAt_ = 0;
    uint64_t kbdIrqAt_ = 0;
    void kbdDeliver() { kbdDefer_ = false; kbdIrqAt_ = instrCount; cpu.raiseIrq(1); }
    bool scanRead_ = true;        // port 60h was read since the last IRQ1; the BIOS INT 9 stub reads it only if not
    bool kbdPending_ = false;     // a scancode was raised on IRQ1 and port 60h has not been read yet
    uint8_t oplAddr_ = 0, oplStatus_ = 0;
    uint8_t dacIndex_ = 0, dacPhase_ = 0, dacReadIndex_ = 0, dacReadPhase_ = 0;
    uint8_t crtcIndex_ = 0, seqIndex_ = 0, gcIndex_ = 0;
    uint16_t crtcLog_ = 0, startLog_ = 0;
    unsigned lastStartLog_ = 0xFFFFFFFFu;
    uint8_t vgaRegs_[3][32] = {{0}};
    uint8_t attrFlip_ = 0, acIndex_ = 0;
    uint8_t ac_[21] = {0};      // attribute controller registers (0-15 palette)
    // One bit per 64 plane offsets written since the last renderPlanar() with a change map; lets it skip untouched memory.
    mutable uint32_t dirty_[32] = {};
    // Access counts per 1K-offset (4 KB of interleaved plane data) block, for sizing an internal-RAM hot window.
    uint32_t heatRd_[64] = {}, heatWr_[64] = {};
    uint8_t* planes_ = nullptr;  // 4 x 64 KB interleaved (byte o*4+plane), placed after the 1 MB in the caller's buffer
    uint8_t latch_[4] = {0, 0, 0, 0};
    void setPlanarMode(bool keepVram = false);
    void setLinearVga();   // mode 13h register defaults (chain-4 on)
    void syncModeX();      // follow sequencer register 04h: chain-4 off enters Mode X, on leaves it
    bool modeX_ = false;
    uint8_t cgaColor_ = 0x30;   // port 3D9: background/border colour, intensity and palette select
    uint8_t cgaCtl_ = 0x0A;     // port 3D8: bit 2 selects the red/cyan/white palette in mode 04h
    int portWarn_ = 0;
    uint16_t wmSeen_[32] = {0};   // distinct VGA write-path combinations already logged (diagnostics)
    int wmSeenN_ = 0;
    int acLog_ = 0;
    int panelTrace_ = 0;
    struct PwRec { uint16_t o, ip; uint8_t v, wm, fn, bm, sre, sr, mask; };   // buffered writes to the panel master area, logged by dumpPanel
    PwRec pwRec_[48];
    int pwN_ = 0;
    unsigned pwTotal_ = 0, pwNonZero_ = 0;
    int fontLog_ = 0;
    int dacLog_ = 0;

    // keyboard / mouse
    std::vector<uint16_t> kbd_;  // scancode<<8 | ascii
    int mx_ = 0, my_ = 0, mb_ = 0;
    int mouseMinX_ = 0, mouseMaxX_ = 639, mouseMinY_ = 0, mouseMaxY_ = 199;
    int mouseLastX_ = 0, mouseLastY_ = 0;
    uint16_t mouseHandlerSeg_ = 0, mouseHandlerOff_ = 0, mouseMask_ = 0;
    int mousePendingMask_ = 0;
    bool mouseShown_ = false;
    bool inMouse_ = false;
    std::string con_;

    void log(const char* fmt, ...) __attribute__((format(printf, 2, 3)));    // debug level only
    void logb(const char* fmt, ...) __attribute__((format(printf, 2, 3)));   // basic level and up: errors and unsupported features
    void buildBios();
    void setCarry(bool c) { cpu.setFlag(otr_x86::F_CF, c); }
    void dosError(uint16_t code) { cpu.r[otr_x86::AX] = code; setCarry(true); }

    // memory arena (paragraph units)
    uint16_t alloc(uint16_t paras, uint16_t* largest);
    bool freeBlock(uint16_t seg);
    bool resize(uint16_t seg, uint16_t paras, uint16_t* maxParas);

    // files
    std::string hostPath(const char* dosPath) const;
    int allocHandle();
    void int21();
    void int10();
    // Text-mode BIOS helpers (cursor lives in the BIOS data area, page 0).
    uint8_t* textBase() { return cpu.mem + (videoMode == 7 ? 0xB0000 : 0xB8000); }
    void textClear();
    void textScroll(bool up, int lines, int attr, int top, int left, int bottom, int right);   // lines 0 = clear the window
    void textPut(int col, int row, uint8_t ch, int attr);   // attr < 0 keeps the cell's attribute
    void teletype(uint8_t ch);
    bool cgaGfx() const { return videoMode == 4 || videoMode == 5 || videoMode == 6; }
    bool egaGfx() const { return cpu.vgaPlanar && (videoMode == 0x0D || videoMode == 0x10 || videoMode == 0x12); }
    void egaPut(int col, int row, uint8_t ch, uint8_t color);   // INT 10h/DOS character output in EGA/VGA planar modes (0D: 8x8 cells, 10/12: 8x14/8x16)
    void egaTeletype(uint8_t ch, uint8_t color);
    void gfxPut(int col, int row, uint8_t ch, uint8_t color);   // INT 10h character output in CGA graphics modes (8x8 cell, 8x16 font rows halved)
    void conOut(uint8_t ch);   // DOS console output: log line and, in text mode, the screen
    void int16();
    void int1a();
    void int33();
    void findFile(bool first);
    std::string readDosString(uint16_t seg, uint16_t off, uint32_t maxLen = 128);
    void advanceTime();
    int idleSkip(int budget);
    void checkMouseCallback();

    std::string findPattern_;
    std::string findDir_;
    std::vector<std::string> findList_;
    size_t findPos_ = 0;
    bool dosTrace_ = true;
    uint32_t warned_[256][8] = {{0}};
    uint16_t trace_[16][7] = {{0}};   // last INT 21h calls: caller CS, IP, AX, BX, CX, DX, DS (dumped on a fault to find what led to it)
    uint8_t traceN_ = 0;
    void dumpTrace();

    // Sound Blaster 16 (DSP 4.05 at 220h, IRQ 5, DMA 1 / 5) and the 8237 DMA controllers behind it.
    struct DmaCh { uint16_t base = 0, cur = 0, baseCnt = 0, curCnt = 0; uint8_t page = 0, mode = 0; bool masked = true; };
    DmaCh dma_[8];
    bool dmaFlip_[2] = {false, false};
    bool dmaIn(uint16_t port, uint8_t& v);
    bool dmaOut(uint16_t port, uint8_t v);
    uint16_t dmaNext(int ch, uint16_t neutral);
    uint8_t sbOut_[16] = {0};
    int sbOutN_ = 0;
    uint8_t sbCmd_ = 0, sbArg_[4] = {0, 0, 0, 0};
    int sbNeed_ = 0, sbHave_ = 0;
    bool sbResetArm_ = false, sbSpeaker_ = false;
    uint8_t sbMixIdx_ = 0, sbMix_[256] = {0}, sbTest_ = 0;
    uint32_t sbRate_ = 22050, sbBlock8_ = 2048, sbBlockLen_ = 0, sbLeft_ = 0;
    bool sbPlay_ = false, sbPaused_ = false, sbIs16_ = false, sbAuto_ = false, sbSigned_ = false, sbStereo_ = false, sbSilent_ = false;
    bool sbIrq8_ = false, sbIrq16_ = false;
    uint64_t sbLast_ = 0, sbAcc_ = 0;
    int sbLog_ = 0;
    void sbReset();
    bool sbIn(uint16_t port, uint8_t& v);
    void sbOutPort(uint16_t port, uint8_t v);
    void sbWrite(uint8_t v);
    void sbExec();
    void sbStart(bool is16, bool autoInit, uint32_t units);
    void sbRaise(bool is16, bool force);
    void sbAdvance();
};

}  // namespace otr_dos
