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
    CHECK_DONE();
}
