# dos_host

Kör DOS-emulatorn (components/otr_dos) på PC för snabb felsökning utan ESP-bygge.

Bygg:

    g++ -std=c++17 -O2 -Icomponents/otr_dos/include tools/dos_host/dos_host.cpp components/otr_dos/otr_dos.cpp components/otr_dos/otr_x86.cpp components/otr_dos/otr_opt.cpp -o dos_host.exe

Kör (tider i emulerade sekunder; bilder sparas som PPM):

    dos_host <spelmapp> VGALEMMI.EXE "/e" <utmapp> --ega64 --log 3:enter 14:f1 22:click=160,100 23:release 40:shot=a 60:end

Fler steg: `type=<text>` skriver tecken (t.ex. `4:type=m`), `key=<scankod>`, `--log3` visar varje INT 21h-anrop, `--opt <fil>` läser en `.opt`.

--trace stegar och skriver ut senaste CS:IP när koden hoppar till nollsidan. Tidsmodellen är emulerad; riktig prestanda måste testas på ESP.

--idle sl�r p� fix=idle. Vid slutet skrivs en PC-histogram, antal instruktioner och REP-element ut.
