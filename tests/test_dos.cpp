// Host test for the DOS/BIOS layer: runs a tiny COM program through INT 10h/21h.
#include "check.h"
#include "otr_dos.h"

#include <stdio.h>
#include <stdlib.h>
#include <cstring>
#include <string>
#include <vector>
#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define MKDIR(p) mkdir(p, 0777)
#endif

static uint8_t g_mem[otr_dos::Dos::kTotalSize];

int main() {
    std::string root = std::string(getenv("TEMP") ? getenv("TEMP") : "/tmp") + "/otr_dos_test";
    MKDIR(root.c_str());
    // mode 13h, pixel (0,0)=7, then write "HI" to a file through INT 21h, exit 3
    static const uint8_t prog[] = {
        0xB8, 0x13, 0x00, 0xCD, 0x10,              // mov ax,13h ; int 10h
        0xB8, 0x00, 0xA0, 0x8E, 0xC0,              // mov ax,A000h ; mov es,ax
        0x26, 0xC6, 0x06, 0x00, 0x00, 0x07,        // mov byte es:[0],7
        0xB4, 0x3C, 0x31, 0xC9, 0xBA, 0x30, 0x01,  // create file, name at 0130h
        0xCD, 0x21,                                // int 21h
        0x93,                                      // xchg ax,bx
        0xB4, 0x40, 0xB9, 0x02, 0x00, 0xBA, 0x2E, 0x01, 0xCD, 0x21,  // write 2 bytes from 012Eh
        0xB4, 0x3E, 0xCD, 0x21,                    // close
        0xB8, 0x03, 0x4C, 0xCD, 0x21,              // exit 3
    };
    std::string com(prog, prog + sizeof(prog));
    com.resize(0x2E - 0x00, 0x90);
    com += "HI";
    com += std::string("OUT.TXT");
    com.push_back('\0');
    std::string path = root + "/T.COM";
    FILE* f = fopen(path.c_str(), "wb");
    CHECK(f != nullptr);
    if (!f) CHECK_DONE();
    fwrite(com.data(), 1, com.size(), f);
    fclose(f);

    otr_dos::Dos dos;
    dos.init(g_mem, root.c_str());
    CHECK(dos.load("T.COM"));
    for (int i = 0; i < 100 && !dos.finished; i++) dos.run(1000);
    CHECK(dos.finished);
    CHECK(dos.videoMode == 0x13);
    CHECK(dos.vram()[0] == 7);
    FILE* o = fopen((root + "/OUT.TXT").c_str(), "rb");
    CHECK(o != nullptr);
    if (o) {
        char b[4] = {0};
        CHECK(fread(b, 1, 2, o) == 2 && b[0] == 'H' && b[1] == 'I');
        fclose(o);
    }
    // INT 21h/4Bh: the parent stays resident and resumes after the child exits; 4Dh returns the child's exit code.
    {
        static const uint8_t code[] = {
            0xB4, 0x4A, 0xBB, 0x00, 0x10, 0xCD, 0x21,
            0x8C, 0xC8, 0xA3, 0x44, 0x01, 0xA3, 0x48, 0x01, 0xA3, 0x4C, 0x01,
            0xBA, 0x80, 0x01, 0xBB, 0x40, 0x01, 0xB8, 0x00, 0x4B, 0xCD, 0x21,
            0xB4, 0x4D, 0xCD, 0x21, 0xB4, 0x4C, 0xCD, 0x21};
        std::string p2(code, code + sizeof(code));
        p2.resize(0x40, '\x90');
        p2 += std::string("\0\0\x60\x01\0\0\x5C\0\0\0\x6C\0\0\0\0\0", 16);
        p2.resize(0x60, '\0');
        p2 += std::string("\x01 \r", 3);
        p2.resize(0x80, '\0');
        p2 += std::string("C.COM\0", 6);
        static const uint8_t child[] = {0xB8, 0x05, 0x4C, 0xCD, 0x21};
        FILE* pf = fopen((root + "/P.COM").c_str(), "wb");
        FILE* cf = fopen((root + "/C.COM").c_str(), "wb");
        CHECK(pf && cf);
        if (!pf || !cf) CHECK_DONE();
        fwrite(p2.data(), 1, p2.size(), pf);
        fwrite(child, 1, sizeof(child), cf);
        fclose(pf);
        fclose(cf);
        otr_dos::Dos xd;
        xd.init(g_mem, root.c_str());
        CHECK(xd.load("P.COM"));
        for (int i = 0; i < 50 && !xd.finished; i++) xd.run(1000);
        CHECK(xd.finished);
        CHECK(xd.exitCode == 5);
    }
    // Cosmo's frame limiter spin: skipped in emulated time until the counter reaches 13.
    {
        static const uint8_t spin[] = {0xFB, 0x83, 0x3E, 0x4E, 0xA4, 0x0D, 0x72, 0xF9, 0xB8, 0x00, 0x4C, 0xCD, 0x21};
        FILE* sf = fopen((root + "/S.COM").c_str(), "wb");
        CHECK(sf != nullptr);
        if (!sf) CHECK_DONE();
        fwrite(spin, 1, sizeof(spin), sf);
        fclose(sf);
        otr_dos::Dos sd;
        sd.init(g_mem, root.c_str());
        CHECK(sd.load("S.COM"));
        for (int i = 0; i < 20; i++) sd.run(1000);
        CHECK(!sd.finished);
        CHECK(sd.spinSkips > 0);
        CHECK(sd.spinInstr > 10000);
        uint8_t* cnt = sd.cpu.mem + ((uint32_t)sd.cpu.s[otr_x86::DS] << 4) + 0xA44E;
        cnt[0] = 13;
        for (int i = 0; i < 20 && !sd.finished; i++) sd.run(1000);
        CHECK(sd.finished);
    }
    // Form B: mov ax,[X] / cmp ax,[bp+6] / jb (bp = 0 so the limit is the word at SS:6).
    {
        static const uint8_t spin[] = {0xFB, 0xA1, 0x6E, 0x98, 0x3B, 0x46, 0x06, 0x72, 0xF8, 0xB8, 0x00, 0x4C, 0xCD, 0x21};
        FILE* sf = fopen((root + "/B.COM").c_str(), "wb");
        CHECK(sf != nullptr);
        if (!sf) CHECK_DONE();
        fwrite(spin, 1, sizeof(spin), sf);
        fclose(sf);
        otr_dos::Dos sd;
        sd.init(g_mem, root.c_str());
        CHECK(sd.load("B.COM"));
        sd.cpu.r[otr_x86::BP] = 0;
        uint8_t* lim = sd.cpu.mem + ((uint32_t)sd.cpu.s[otr_x86::SS] << 4) + 6;
        lim[0] = 5; lim[1] = 0;
        for (int i = 0; i < 20; i++) sd.run(1000);
        CHECK(!sd.finished);
        CHECK(sd.spinSkips > 0);
        uint8_t* cnt = sd.cpu.mem + ((uint32_t)sd.cpu.s[otr_x86::DS] << 4) + 0x986E;
        cnt[0] = 5;
        for (int i = 0; i < 20 && !sd.finished; i++) sd.run(1000);
        CHECK(sd.finished);
    }
    // Incremental planar redraw must equal a full redraw.
    {
        otr_dos::Dos pd;
        pd.init(g_mem, root.c_str());
        pd.cpu.vgaPlanar = true;
        const int H = pd.planarHeight();
        std::vector<uint8_t> inc(640 * 480, 0), ref(640 * 480, 0);
        std::vector<uint32_t> seen(80 * 480, 0);
        int y0, y1;
        pd.renderPlanar(inc.data(), 640, seen.data(), true, &y0, &y1);
        for (int i = 0; i < 3000; i++) {
            pd.vgaWr(0xA0000 + (uint32_t)((i * 977) % (80 * H)), (uint8_t)(i * 37));
            if (i % 50 == 0) {
                pd.renderPlanar(inc.data(), 640, seen.data(), false, &y0, &y1);
                pd.renderPlanar(ref.data(), 640);
                CHECK(memcmp(inc.data(), ref.data(), size_t(640) * H) == 0);
            }
        }
        pd.renderPlanar(inc.data(), 640, seen.data(), false, &y0, &y1);
        CHECK(y1 < y0);
    }
    // Two alternating buffers stay equal to a full redraw when each merges the other one's consumed dirty map.
    {
        otr_dos::Dos pd;
        pd.init(g_mem, root.c_str());
        pd.cpu.vgaPlanar = true;
        const int H = pd.planarHeight();
        std::vector<uint8_t> buf[2] = {std::vector<uint8_t>(640 * 480, 0), std::vector<uint8_t>(640 * 480, 0)}, ref(640 * 480, 0);
        std::vector<uint32_t> seen[2] = {std::vector<uint32_t>(80 * 480, 0), std::vector<uint32_t>(80 * 480, 0)};
        bool valid[2] = {false, false};
        uint32_t carry[32] = {}, cur[32];
        int y0, y1, w = 0;
        for (int i = 0; i < 4000; i++) {
            pd.vgaWr(0xA0000 + (uint32_t)((i * 977) % (80 * H)), (uint8_t)(i * 37));
            if (i % 40 == 0) {
                pd.dirtyRead(cur);
                pd.dirtyMerge(carry);
                pd.renderPlanar(buf[w].data(), 640, seen[w].data(), !valid[w], &y0, &y1);
                valid[w] = true;
                memcpy(carry, cur, sizeof(carry));
                pd.renderPlanar(ref.data(), 640);
                CHECK(memcmp(buf[w].data(), ref.data(), size_t(640) * H) == 0);
                w ^= 1;
            }
        }
    }
    // Keys pressed before the game's INT 9 handler runs are all delivered in order, one per port 60h read.
    {
        otr_dos::Dos kd;
        kd.init(g_mem, root.c_str());
        kd.cpu.wr16(0, 9 * 4, 0x1234); kd.cpu.wr16(0, 9 * 4 + 2, 0x2000);
        kd.key(0x48, 0, true); kd.key(0x4D, 0, true); kd.key(0x48, 0, false);
        CHECK(kd.in8(0x60) == 0x48);
        CHECK(kd.in8(0x60) == 0x4D);
        CHECK(kd.in8(0x60) == 0xC8);
        CHECK(kd.in8(0x60) == 0xC8);
        kd.key(0x4D, 0, false);
        CHECK(kd.in8(0x60) == 0xCD);
    }
    {
        otr_dos::Dos sd;
        sd.init(g_mem, root.c_str());
        sd.key(0x2A, 0, true);
        CHECK(sd.cpu.rd8(0x40, 0x17) == 2);
        sd.key(0x2A, 0, false);
        CHECK(sd.cpu.rd8(0x40, 0x17) == 0);
    }
    // EGA mode 0Dh: 320x200 doubled to 640 wide, pel panning shifts the picture left, incremental == full.
    {
        otr_dos::Dos ed;
        ed.init(g_mem, root.c_str());
        ed.cpu.vgaPlanar = true;
        ed.videoMode = 0x0D;
        for (int i = 0; i < 16; i++) { ed.out8(0x3C0, (uint8_t)i); ed.out8(0x3C0, (uint8_t)i); }
        CHECK(ed.planarHeight() == 200);
        ed.out8(0x3CE, 8); ed.out8(0x3CF, 0xFF);   // bit mask
        ed.out8(0x3C4, 2); ed.out8(0x3C5, 0x0F);   // map mask
        ed.vgaWr(0xA0000 + 1, 0x80);   // pixel 8 of row 0 = index 15
        std::vector<uint8_t> a(640 * 200, 0), b(640 * 200, 0);
        std::vector<uint32_t> seen(80 * 200, 0);
        int y0, y1;
        ed.renderPlanar(a.data(), 640, seen.data(), true, &y0, &y1);
        CHECK(a[16] == 15 && a[17] == 15 && a[15] == 0 && a[18] == 0);
        ed.out8(0x3C0, 0x33); ed.out8(0x3C0, 3);   // pan 3
        ed.renderPlanar(a.data(), 640, seen.data(), true, &y0, &y1);
        ed.renderPlanar(b.data(), 640);
        CHECK(memcmp(a.data(), b.data(), size_t(640) * 200) == 0);
        CHECK(b[10] == 15 && b[11] == 15 && b[9] == 0);
    }
    // Write mode 1 latch copy (fast path) copies all four planes of the last read byte.
    {
        otr_dos::Dos ld;
        ld.init(g_mem, root.c_str());
        ld.cpu.vgaPlanar = true;
        ld.videoMode = 0x0D;
        for (int i = 0; i < 16; i++) { ld.out8(0x3C0, (uint8_t)i); ld.out8(0x3C0, (uint8_t)i); }
        ld.out8(0x3CE, 8); ld.out8(0x3CF, 0xFF);
        ld.out8(0x3C4, 2); ld.out8(0x3C5, 0x0F);
        ld.vgaWr(0xA0000, 0x80);
        ld.out8(0x3C4, 2); ld.out8(0x3C5, 0x05);   // only planes 0 and 2 get the copy
        ld.vgaRd(0xA0000);
        ld.out8(0x3CE, 5); ld.out8(0x3CF, 1);
        ld.vgaWr(0xA0001, 0x00);
        CHECK(ld.planarPixel(8, 0) == 5);
        ld.out8(0x3C4, 2); ld.out8(0x3C5, 0x0F);
        ld.vgaWr(0xA0002, 0x00);
        CHECK(ld.planarPixel(16, 0) == 15);
    }
    // Bulk REP STOSB / MOVSB helpers match the per-byte VGA path.
    {
        otr_dos::Dos a, b;
        for (otr_dos::Dos* d : {&a, &b}) {
            d->init(g_mem, root.c_str());
            d->cpu.vgaPlanar = true;
            d->videoMode = 0x0D;
            d->out8(0x3CE, 8); d->out8(0x3CF, 0xFF);
            d->out8(0x3C4, 2); d->out8(0x3C5, 0x0F);
        }
        for (uint32_t i = 0; i < 40; i++) { a.vgaWr(0xA0000 + i, (uint8_t)(i * 3)); b.vgaWr(0xA0000 + i, (uint8_t)(i * 3)); }
        CHECK(a.vgaFill(0xA0100, 24, 0x5A));
        for (uint32_t i = 0; i < 24; i++) b.vgaWr(0xA0100 + i, 0x5A);
        for (otr_dos::Dos* d : {&a, &b}) { d->out8(0x3CE, 5); d->out8(0x3CF, 1); }
        CHECK(a.vgaCopy(0xA0200, 0xA0000, 40));
        for (uint32_t i = 0; i < 40; i++) { b.vgaRd(0xA0000 + i); b.vgaWr(0xA0200 + i, 0); }
        CHECK(!a.vgaCopy(0xA0001, 0xA0000, 8));   // dst above src overlaps: left to the byte path
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 320; x++) CHECK(a.planarPixel(x, y) == b.planarPixel(x, y));
    }
    // Sound Blaster: reset handshake, DSP version, and 8-bit single-cycle DMA playback with IRQ 5.
    {
        FILE* lf = fopen((root + "/LOOP.COM").c_str(), "wb");
        const uint8_t loop[] = {0xEB, 0xFE};
        fwrite(loop, 1, 2, lf);
        fclose(lf);
        static int16_t got[64]; static int gotN = 0; static uint32_t gotRate = 0;
        otr_dos::Dos sd;
        sd.init(g_mem, root.c_str());
        sd.pcmCb = [](void*, const int16_t* s, int n, uint32_t r) { for (int i = 0; i < n && gotN < 64; i++) got[gotN++] = s[i]; gotRate = r; };
        CHECK(sd.load("LOOP.COM"));
        sd.out8(0x226, 1); sd.out8(0x226, 0);
        CHECK(sd.in8(0x22E) & 0x80);
        CHECK(sd.in8(0x22A) == 0xAA);
        sd.out8(0x22C, 0xE1);
        CHECK(sd.in8(0x22A) == 4 && sd.in8(0x22A) == 5);
        sd.out8(0x22C, 0xE0); sd.out8(0x22C, 0x5A);
        CHECK(sd.in8(0x22A) == 0xA5);
        const uint32_t buf = 0x20000;
        for (int i = 0; i < 8; i++) g_mem[buf + i] = (uint8_t)(128 + i * 8);
        sd.out8(0x0A, 5); sd.out8(0x0C, 0); sd.out8(0x0B, 0x49);
        sd.out8(0x02, 0x00); sd.out8(0x02, 0x00);   // address 0000
        sd.out8(0x83, 0x02);                        // page 2 -> 20000h
        sd.out8(0x03, 7); sd.out8(0x03, 0);         // 8 bytes
        sd.out8(0x0A, 1);
        sd.out8(0x22C, 0x40); sd.out8(0x22C, 0xB0);   // time constant 176 = 12500 Hz
        sd.out8(0x22C, 0x14); sd.out8(0x22C, 7); sd.out8(0x22C, 0);
        for (int i = 0; i < 20; i++) sd.run(2000);
        CHECK(gotN == 8 && gotRate == 12500);
        CHECK(gotN == 8 && got[0] == 0 && got[7] == 56 * 256);
        CHECK(sd.sbIrqCount == 1);
    }
    // Text mode: teletype output lands in B800:0000 with the cursor advanced, and renderText draws it.
    {
        static const uint8_t txt[] = {
            0xB8, 0x03, 0x00, 0xCD, 0x10,              // mov ax,3 ; int 10h
            0xB8, 0x41, 0x0E, 0xCD, 0x10,              // teletype 'A'
            0xB8, 0x42, 0x0E, 0xCD, 0x10,              // teletype 'B'
            0xB4, 0x0F, 0xCD, 0x10,                    // get video mode
            0xB8, 0x00, 0x4C, 0xCD, 0x21,              // exit
        };
        FILE* tf = fopen((root + "/TX.COM").c_str(), "wb");
        CHECK(tf != nullptr);
        if (!tf) CHECK_DONE();
        fwrite(txt, 1, sizeof(txt), tf);
        fclose(tf);
        otr_dos::Dos td;
        td.init(g_mem, root.c_str());
        CHECK(td.load("TX.COM"));
        for (int i = 0; i < 100 && !td.finished; i++) td.run(1000);
        CHECK(td.finished);
        CHECK(td.textMode() && td.textCols() == 80);
        const uint8_t* m = td.textMem();
        CHECK(m[0] == 'A' && m[1] == 7 && m[2] == 'B' && m[3] == 7 && m[4] == ' ');
        CHECK(td.cpu.mem[0x450] == 2 && td.cpu.mem[0x451] == 0);
        td.cpu.mem[0xB8000 + 160] = 0xDB;   // solid block, yellow on red
        td.cpu.mem[0xB8000 + 161] = 0x4E;
        static uint8_t fb[640 * 400];
        td.renderText(fb, 640);
        int fg = 0, bg = 0;
        for (int y = 0; y < 16; y++) for (int x = 0; x < 8; x++) { if (fb[y * 640 + x] == 7) fg++; else if (fb[y * 640 + x] == 0) bg++; }
        CHECK(fg > 10 && bg > 10 && fg + bg == 128);
        bool solid = true;
        for (int y = 16; y < 32; y++) for (int x = 0; x < 8; x++) solid = solid && fb[y * 640 + x] == 14;
        CHECK(solid);
    }
    // INT 10h AH=11 AL=00 loads a user font (8 rows per glyph); renderText draws it.
    {
        static const uint8_t fnt[] = {
            0xB8, 0x03, 0x00, 0xCD, 0x10,              // set mode 3
            0x0E, 0x07,                                // push cs ; pop es
            0xB8, 0x00, 0x11, 0xB7, 0x08,              // ax=1100h, bh=8
            0xB9, 0x01, 0x00, 0xBA, 0x01, 0x00,        // cx=1 char, dx=first char 1
            0xBD, 0x1C, 0x01, 0xCD, 0x10,              // bp=data (0x11C) ; int 10h
            0xB8, 0x00, 0x4C, 0xCD, 0x21,              // exit
            0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
        };
        FILE* ff = fopen((root + "/FN.COM").c_str(), "wb");
        CHECK(ff != nullptr);
        if (!ff) CHECK_DONE();
        fwrite(fnt, 1, sizeof(fnt), ff);
        fclose(ff);
        otr_dos::Dos fd;
        fd.init(g_mem, root.c_str());
        CHECK(fd.pal[7][0] == 42 && fd.pal[15][2] == 63);   // palette valid before any mode set
        CHECK(fd.load("FN.COM"));
        for (int i = 0; i < 100 && !fd.finished; i++) fd.run(1000);
        CHECK(fd.finished);
        fd.cpu.mem[0xB8000] = 1;
        fd.cpu.mem[0xB8001] = 0x1F;
        static uint8_t fb2[640 * 400];
        fd.renderText(fb2, 640);
        int on = 0, off = 0;
        for (int y = 0; y < 16; y++) for (int x = 0; x < 8; x++) { if (fb2[y * 640 + x] == 15) on++; else if (fb2[y * 640 + x] == 1) off++; }
        CHECK(on == 64 && off == 64);
    }
    // Mode X: mode 13h, chain-4 off, writes are map-masked into planes, render reads x&3 planes.
    {
        static const uint8_t mx[] = {0xB8, 0x13, 0x00, 0xCD, 0x10, 0xB8, 0x00, 0x4C, 0xCD, 0x21};
        FILE* ff = fopen((root + "/MX.COM").c_str(), "wb");
        CHECK(ff != nullptr);
        if (!ff) CHECK_DONE();
        fwrite(mx, 1, sizeof(mx), ff);
        fclose(ff);
        otr_dos::Dos d;
        d.init(g_mem, root.c_str());
        CHECK(d.load("MX.COM"));
        for (int i = 0; i < 100 && !d.finished; i++) d.run(1000);
        CHECK(d.videoMode == 0x13 && !d.modeX() && d.width() == 320 && d.height() == 200);
        d.cpu.mem[0xA0000 + 5] = 77;   // linear pixel 5 survives the switch
        d.out8(0x3C4, 4); d.out8(0x3C5, 0x06);   // chain-4 off
        CHECK(d.modeX() && d.planar() && d.height() == 200);
        d.out8(0x3C4, 2); d.out8(0x3C5, 0x04);   // map mask: plane 2 only
        d.cpu.wr8(0xA000, 0x0000, 9);
        d.out8(0x3C5, 0x0F);
        static uint8_t fb[640 * 480];
        d.renderModeX(fb, 640);
        CHECK(fb[10] == 77 && fb[11] == 77);   // pixel 5 = plane 1, offset 1
        CHECK(fb[4] == 9 && fb[0] == 0 && fb[2] == 0);   // pixel 2 = plane 2, offset 0
        d.out8(0x3C4, 4); d.out8(0x3C5, 0x0E);   // chain-4 on again
        CHECK(!d.modeX() && d.cpu.mem[0xA0000 + 2] == 9 && d.cpu.mem[0xA0000 + 5] == 77);
    }
    // CGA mode 04h: interlaced banks, palette 1, 2 bits per pixel; mode 06h: 1 bpp.
    {
        static const uint8_t cg[] = {0xB8, 0x04, 0x00, 0xCD, 0x10, 0xB8, 0x00, 0x4C, 0xCD, 0x21};
        FILE* ff = fopen((root + "/CG.COM").c_str(), "wb");
        CHECK(ff != nullptr);
        if (!ff) CHECK_DONE();
        fwrite(cg, 1, sizeof(cg), ff);
        fclose(ff);
        otr_dos::Dos d;
        d.init(g_mem, root.c_str());
        CHECK(d.load("CG.COM"));
        for (int i = 0; i < 100 && !d.finished; i++) d.run(1000);
        CHECK(d.cgaMode() && d.width() == 320 && d.height() == 200);
        d.cpu.mem[0xB8000] = 0x1B;            // pixels 0,1,2,3 = 0,1,2,3 on row 0
        d.cpu.mem[0xB8000 + 0x2000 + 80] = 0xC0;   // row 3, pixel 0 = colour 3
        static uint8_t fb[640 * 200];
        d.renderCga(fb, 640);
        CHECK(fb[0] == 0 && fb[2] == 11 && fb[4] == 13 && fb[6] == 15 && fb[1] == 0);
        CHECK(fb[3 * 640] == 15 && fb[1 * 640] == 0);
        d.out8(0x3D9, 0x00);   // VGA ignores the CGA colour-select port
        d.renderCga(fb, 640);
        CHECK(fb[2] == 11 && fb[4] == 13 && fb[6] == 15);
    }    // The default INT 08h handler chains to INT 1Ch (user timer tick).
    {
        static const uint8_t tk[] = {
            0x31, 0xC0, 0x8E, 0xC0, 0x26, 0xC7, 0x06, 0x70, 0x00, 0x20, 0x01,   // es:[1Ch*4] = 0120h
            0x8C, 0xC8, 0x26, 0xA3, 0x72, 0x00, 0xFB,                           // es:[1Ch*4+2] = cs ; sti
            0x83, 0x3E, 0x00, 0x02, 0x03, 0x72, 0xF9,                           // wait until [0200h] >= 3
            0xB8, 0x00, 0x4C, 0xCD, 0x21, 0x90, 0x90,
            0xFF, 0x06, 0x00, 0x02, 0xCF,                                       // handler: inc word [0200h] ; iret
        };
        FILE* ff = fopen((root + "/TK.COM").c_str(), "wb");
        CHECK(ff != nullptr);
        if (!ff) CHECK_DONE();
        fwrite(tk, 1, sizeof(tk), ff);
        fclose(ff);
        otr_dos::Dos d;
        d.init(g_mem, root.c_str());
        CHECK(d.load("TK.COM"));
        for (int i = 0; i < 5000 && !d.finished; i++) d.run(1000);
        CHECK(d.finished);
    }    CHECK_DONE();
}
