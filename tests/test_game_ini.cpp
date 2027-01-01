// Host test for main/game_ini.{h,cpp}
#include <string.h>

#include "check.h"
#include "game_ini.h"

int main()
{
    uint32_t ips = 0;
    CHECK(GameIni::parseMips("2.7", ips) && ips == 2700000);
    { int bad = 0; CHECK(GameIni::parseFixes("EGA64, nopageselect", bad) == 3 && bad == 0);
      CHECK(GameIni::parseFixes("cgaports", bad) == 4 && bad == 0);
      CHECK(GameIni::parseFixes("ega64,foo", bad) == 1 && bad == 1);
      CHECK(GameIni::parseFixes("ega64,idle", bad) == 9 && bad == 1);
      CHECK(GameIni::parseFixes("noblaster", bad) == GameIni::FixNoBlaster && bad == 1); }
    { GameIni::Game g; GameIni::parseGame("Group=Keen\nGroupDescription=Keen 1-6 and Dreams\n", "x", g);
      CHECK(!strcmp(g.group, "Keen") && !strcmp(g.groupDescription, "Keen 1-6 and Dreams") && g.unknownKeys == 0); }
    { GameIni::Game g; GameIni::parseGame("type=scumm\nversion=5\ngameid=Monkey2\npattern=monkey2.%03d\nindex=roomnum\nfeatures=old256,use_key\nmusic=soundfont\nfiles=monkey2.000,monkey2.001\n", "x", g);
      CHECK(!strcmp(g.gameId, "monkey2") && g.version == 5 && !strcmp(g.pattern, "monkey2.%03d") && !strcmp(g.index, "roomnum") && !strcmp(g.features, "old256,use_key") && !strcmp(g.music, "soundfont") && !strcmp(g.files, "monkey2.000,monkey2.001") && g.unknownKeys == 0); }
    { GameIni::Game g; GameIni::parseGame("fix=ega64\n", "x", g); CHECK(g.fixes == GameIni::FixEga64 && g.unknownKeys == 0); }
    CHECK(GameIni::parseMips("2,7", ips) && ips == 2700000);
    CHECK(GameIni::parseMips("0.5", ips) && ips == 500000);
    CHECK(GameIni::parseMips("0.2", ips) && ips == 200000);
    CHECK(!GameIni::parseMips("0.05", ips));
    CHECK(GameIni::parseMips("8", ips) && ips == 8000000);
    CHECK(GameIni::parseMips("3,05", ips) && ips == 3050000);
    CHECK(!GameIni::parseMips("0.09", ips));
    CHECK(!GameIni::parseMips("8.1", ips));
    CHECK(!GameIni::parseMips("", ips));
    CHECK(!GameIni::parseMips("abc", ips));
    CHECK(!GameIni::parseMips("2.7.1", ips));
    CHECK(!GameIni::parseMips(".", ips));

    CHECK(GameIni::safeRelPath("TIM.EXE"));
    CHECK(GameIni::safeRelPath("bin/tim.opt"));
    CHECK(!GameIni::safeRelPath("../x"));
    CHECK(!GameIni::safeRelPath("a/../x"));
    CHECK(!GameIni::safeRelPath("/etc/x"));
    CHECK(!GameIni::safeRelPath("C:/x"));
    CHECK(!GameIni::safeRelPath("a\\b"));
    CHECK(!GameIni::safeRelPath(""));
    CHECK(GameIni::safeRelPath("a..b"));

    GameIni::Entry cat;
    GameIni::parseCategory("\xEF\xBB\xBF# comment\r\nTitle=\xC3\x84ventyr\r\nDescription = Samling\r\nSortorder=10\r\nHidden=0\r\nbogus=1\r\n", "adventure", cat);
    CHECK(!strcmp(cat.title, "\xC3\x84ventyr"));
    CHECK(!strcmp(cat.description, "Samling"));
    CHECK(cat.sortOrder == 10 && !cat.hidden);
    CHECK(cat.unknownKeys == 1 && !strcmp(cat.firstUnknown, "bogus"));

    GameIni::parseCategory("", "oldies", cat);
    CHECK(!strcmp(cat.title, "oldies") && cat.sortOrder == 1000 && !cat.description[0]);
    GameIni::parseCategory(nullptr, "x", cat);
    CHECK(!strcmp(cat.title, "x"));
    GameIni::parseCategory("sortorder=abc\nhidden=yes\n", "x", cat);
    CHECK(cat.sortOrder == 1000 && cat.hidden);

    GameIni::Game g;
    GameIni::parseGame("type=DOS\nexecute=COSMO1.EXE\nclock=2,7\ncontrols=Buttons\n;x\nTITLE=\"Cosmo 1\"\n", "cc1", g);
    CHECK(!strcmp(g.type, "dos") && !strcmp(g.execute, "COSMO1.EXE"));
    CHECK(g.clockIps == 2700000 && !g.clockRejected);
    CHECK(!strcmp(g.controls, "buttons") && !strcmp(g.title, "Cosmo 1"));
    CHECK(g.unknownKeys == 0 && !g.pathRejected);

    GameIni::parseGame("execute=..\\x.exe\noptimize=/abs\nclock=99\nversion=3\nengine=AGI\nweird=1\n", "g", g);
    CHECK(g.pathRejected && !g.execute[0] && !g.optimize[0]);
    CHECK(g.clockRejected && g.clockIps == 0);
    CHECK(g.version == 3 && !strcmp(g.engine, "agi"));
    CHECK(g.unknownKeys == 1 && !strcmp(g.title, "g"));
    GameIni::parseGame("pointer=OFF\n", "g", g);
    CHECK(g.hidePointer);
    GameIni::parseGame("execute=VGALEMMI.EXE\nargs=/e\n", "g", g);
    CHECK(!g.hidePointer);
    CHECK(!strcmp(g.execute, "VGALEMMI.EXE") && !strcmp(g.args, "/e"));
    CHECK(g.logLevel == 0 && g.showMips);
    GameIni::parseGame("sensitivity=150\n", "g", g);
    CHECK(g.mouseSpeed == 150);
    GameIni::parseGame("sensitivity=9000\n", "g", g);
    CHECK(g.mouseSpeed == 400);
    GameIni::parseGame("extmouse=60\n", "g", g);
    CHECK(g.extMouseSpeed == 60);
    GameIni::parseGame("mips=off\n", "g", g);
    CHECK(!g.showMips);
    GameIni::parseGame("log=Debug\n", "g", g);
    CHECK(g.logLevel == 2);
    GameIni::parseGame("log=basic\n", "g", g);
    CHECK(g.logLevel == 1);
    GameIni::parseGame("log=bogus\n", "g", g);
    CHECK(g.logLevel == 0);

    GameIni::parseGame("noequals\n=novalue\ntitle=A=B\n", "g", g);
    CHECK(!strcmp(g.title, "A=B") && g.unknownKeys == 0);
    // Layout: presets, explicit values, decimals with comma, rejects.
    GameIni::parseGame("controls=buttons\n", "g", g);
    CHECK(!strcmp(g.layout.preset, "platformer") && g.layout.aspectW == 4 && g.layout.nButtons == 18);
    GameIni::parseGame("", "g", g);
    CHECK(!strcmp(g.layout.preset, "mouse") && g.layout.nButtons == 3 && g.layout.margin[0] == 125);
    GameIni::parseGame("aspect=16:9\nmargin=0|5,5|0|10\nbutton=Jump|ctrl|1,5|80|20|15|green\nbutton=Cheat|c+0+f10|50|80|10|10\n"
                       "button=Bad|nokey|0|0|10|10\nbutton=Over|ctrl|95|0|10|10\nbutton=Mid|a+b+c+d|0|0|1|1\n", "g", g);
    CHECK(g.layout.aspectW == 16 && g.layout.aspectH == 9 && g.layout.hasMargin);
    CHECK(g.layout.margin[1] == 55 && g.layout.margin[3] == 100);
    CHECK(g.layout.nButtons == 2 && g.layout.badLines == 3);
    CHECK(g.layout.buttons[0].x == 15 && g.layout.buttons[0].w == 200 && !strcmp(g.layout.buttons[0].color, "green"));
    GameIni::parseGame("layout=none\ncontrols=buttons\nmargin=60|0|50|0\naspect=0:3\n", "g", g);
    CHECK(g.layout.nButtons == 0 && !g.layout.hasMargin && g.layout.badLines == 2);
    GameIni::KeySpec ks;
    CHECK(GameIni::resolveKeys("CTRL", ks) && ks.kind == GameIni::KeySpec::Key && ks.sc[0] == 0x1D);
    CHECK(GameIni::resolveKeys("f10+shift+g", ks) && ks.kind == GameIni::KeySpec::Macro && ks.n == 3 && ks.sc[2] == 0x22);
    CHECK(GameIni::resolveKeys("<", ks) && ks.kind == GameIni::KeySpec::Macro && ks.n == 2 && ks.sc[0] == 0x2A && ks.sc[1] == 0x33);
    CHECK(GameIni::resolveKeys(">", ks) && ks.n == 2 && ks.sc[1] == 0x34);
    CHECK(GameIni::resolveKeys("!", ks) && ks.sc[0] == 0x2A && ks.sc[1] == 0x02);
    CHECK(GameIni::resolveKeys(",", ks) && ks.kind == GameIni::KeySpec::Key && ks.sc[0] == 0x33);
    CHECK(GameIni::resolveKeys("+", ks) && ks.n == 2 && ks.sc[1] == 0x0D);
    CHECK(!GameIni::resolveKeys("ctrl+<", ks) || ks.n == 3);
    CHECK(GameIni::resolveKeys("@back", ks) && ks.kind == GameIni::KeySpec::Back);
    CHECK(!GameIni::resolveKeys("", ks) && !GameIni::resolveKeys("a+", ks));
    // '>' macros.
    GameIni::Macro m;
    CHECK(GameIni::resolveKeys(">x{*3}", ks) && ks.kind == GameIni::KeySpec::Sequence);
    CHECK(GameIni::compileMacro(">x{*3}", m) && m.n == 6 && m.steps[0].down && m.steps[0].sc == 0x2D && m.steps[0].ascii == 'x'
          && !m.steps[1].down && m.steps[2].down && m.steps[4].down && !m.steps[5].down);
    CHECK(GameIni::compileMacro(">x{d200}x", m) && m.n == 4 && m.steps[1].delayMs == 260 && m.steps[3].delayMs == 60);
    CHECK(GameIni::compileMacro(">!", m) && m.n == 4 && m.steps[0].sc == 0x2A && m.steps[1].sc == 0x02 && m.steps[1].ascii == '!'
          && !m.steps[2].down && m.steps[2].sc == 0x02 && m.steps[3].sc == 0x2A);
    // [shift]{+}1 holds shift across the key: down shift, down 1, up 1, up shift; [shift]1 releases shift first.
    CHECK(GameIni::compileMacro(">[shift]{+}1", m) && m.n == 4 && m.steps[0].down && m.steps[0].sc == 0x2A && m.steps[1].sc == 0x02
          && !m.steps[2].down && m.steps[2].sc == 0x02 && !m.steps[3].down && m.steps[3].sc == 0x2A);
    CHECK(GameIni::compileMacro(">[shift]1", m) && m.n == 4 && !m.steps[1].down && m.steps[1].sc == 0x2A && m.steps[2].sc == 0x02);
    CHECK(GameIni::compileMacro(">[tab]{&}[f12]{&}[del]", m) && m.n == 6 && m.steps[2].sc == 0x53 && m.steps[3].sc == 0x53 && !m.steps[3].down);
    CHECK(GameIni::compileMacro(">{h20}{g10}a", m) && m.steps[0].delayMs == 20 && m.steps[1].delayMs == 10);
    CHECK(GameIni::compileMacro(">\\{", m) && m.steps[1].ascii == '{' && m.steps[0].sc == 0x2A);
    CHECK(!GameIni::compileMacro(">", m) && !GameIni::compileMacro(">[nokey]", m) && !GameIni::compileMacro(">a{&}", m));
    CHECK(!GameIni::compileMacro(">{&}a", m) && !GameIni::compileMacro(">a{+", m) && !GameIni::compileMacro(">[shift]{+}{*2}", m));
    CHECK(!GameIni::compileMacro(">x{*0}", m) && !GameIni::compileMacro(">x{*99}", m) && !GameIni::compileMacro(">a]", m));
    CHECK(!GameIni::compileMacro(">{d5}", m) && GameIni::compileMacro(">a{*2}{d50}b", m) && m.n == 6);
    {
        GameIni::Game g;
        GameIni::parseGame("type=dos\nexecute=A.EXE\njoystick=5|50|20|40\njoy.up=w\njoy.left=a\njoy.right = d+shift\njoy.downright=>[down]{&}[right]\njoy.deadzone=30\njoy.bogus=x\njoy.down=a+b+c\n", "f", g);
        const GameIni::JoyDef &j = g.layout.joy;
        uint8_t sc[4];
        int n;
        const char *mac;
        CHECK(j.present && j.x == 50 && j.y == 500 && j.w == 200 && j.h == 400 && j.deadzone == 30 && j.diagonals);
        CHECK(g.layout.badLines == 2);   // unknown direction and three keys
        CHECK(GameIni::joyBinding(j, GameIni::JoyUp, sc, n, mac) && n == 1 && sc[0] == 0x11 && !mac);
        CHECK(GameIni::joyBinding(j, GameIni::JoyDown, sc, n, mac) && n == 1 && sc[0] == 0x50);   // default arrow
        CHECK(GameIni::joyBinding(j, GameIni::JoyRight, sc, n, mac) && n == 2 && sc[0] == 0x20 && sc[1] == 0x2A);
        CHECK(GameIni::joyBinding(j, GameIni::JoyUpLeft, sc, n, mac) && n == 2 && sc[0] == 0x11 && sc[1] == 0x1E);
        CHECK(GameIni::joyBinding(j, GameIni::JoyDownRight, sc, n, mac) && mac && mac[0] == '>' && n == 0);
        CHECK(GameIni::joyBinding(j, GameIni::JoyUpRight, sc, n, mac) && n == 3 && sc[0] == 0x11);
        GameIni::parseGame("joystick=5|50|20\njoy.diag=off\njoy.diag=maybe\n", "f", g);
        CHECK(!g.layout.joy.present && !g.layout.joy.diagonals && g.layout.badLines == 2);
        GameIni::parseGame("type=dos\nexecute=A.EXE\njoystick=5|50|20|40\n", "f", g);
        CHECK(GameIni::joyBinding(g.layout.joy, GameIni::JoyDownLeft, sc, n, mac) && n == 2 && sc[0] == 0x50 && sc[1] == 0x4B);
        CHECK(!GameIni::joyBinding(g.layout.joy, GameIni::JoyCenter, sc, n, mac));   // no default for the centre
        GameIni::parseGame("type=dos\nexecute=A.EXE\njoystick=5|50|20|40\njoy.center=|\n", "f", g);
        CHECK(g.layout.badLines == 0 && GameIni::joyBinding(g.layout.joy, GameIni::JoyCenter, sc, n, mac) && n >= 1 && !mac);
    }
    {
        GameIni::Game g;
        GameIni::parseGame("type=scumm\nengine=sq1\naspect=8:5\nmargin=0|0|20|16,7\npad=80,8|44,2|18,5|44,2\nbutton=Skriv|@type|0|84,2|9,5|15|green\nbutton=^|up|10|84,2|9,5|15\nbutton=N|note:c|20|84,2|9,5|15\nbutton=X|@bogus|30|84,2|9,5|15\n", "f", g);
        CHECK(g.layout.aspectW == 8 && g.layout.nButtons == 3 && g.layout.pad.present && g.layout.pad.x == 808 && g.layout.badLines == 1);
        GameIni::ScummAct a;
        CHECK(GameIni::resolveScumm("@type", a) && a.kind == GameIni::ScummAct::Type);
        CHECK(GameIni::resolveScumm("up", a) && a.kind == GameIni::ScummAct::Key && a.code == 17);
        CHECK(GameIni::resolveScumm("note:C", a) && a.kind == GameIni::ScummAct::Note && a.code == 'C');
        CHECK(GameIni::resolveScumm("5", a) && a.code == '5' && !GameIni::resolveScumm("@bogus", a));
        GameIni::parseGame("type=scumm\nengine=sq1\n", "f", g);   // no DOS preset for SCUMM
        CHECK(g.layout.nButtons == 0 && !g.layout.aspectW && !g.layout.hasMargin);
    }
    CHECK_DONE();
}
