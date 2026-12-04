# Önskelista

Idéer som inte är planerade leveranser. Poster här är **inte** implementerade; flytta dem till en
arbetsplan (`docs/*_TODO.md`) när de tas upp.

## Egna handmikrofoner för Supernova och MIDI-karaoke (idé 2026-12-04)

Ägarens idé inför poängräkning. Att sjunga mot enhetens egen mikrofon är opraktiskt, och poängräkning
tar extra resurser på P4/S3. Lösning: egna trådlösa handmikrofoner som gör poängräkningen själva.

**Maskinvara (beställd av ägaren):** ESP32-S3-moduler, digitala MEMS-mikrofoner (I²S/PDM) och
batteri. Eventuellt en liten skärm på micken med poäng och sjungen text.

**Arbetsfördelning**
- Huvudenheten (P4/S3) spelar låt/video och skickar synkmeddelanden; ingen ljudanalys där.
- Micken tar emot låtens UltraStar-`.txt` (noter, BPM, `#GAP`) före sången.
- Micken mäter sångarens tonhöjd, avgör om rätt ton hålls och räknar poäng, inklusive
  bonusvarianter likt UltraStar (t.ex. golden notes, rap/freestyle). Poängmodellen väljs senare.
- Under sången behövs bara synk (tidsreferens, start/paus/spola, ev. löpande poäng tillbaka).

**Öppna frågor**
- Eget protokoll och transport: ESP-NOW, Wi-Fi (UDP/WebSocket) eller BLE; räckvidd, latens och
  samexistens med enhetens Wi-Fi (P4 använder C6-radio).
- Överföring av `.txt` till micken (storlek, cache per låt) och identifiering av låtversion.
- Synk vid lokal visning (enhetens klocka/`#GAP`/videosynkjustering) och vid webbuppspelning
  (webbläsarens uppspelningsposition och nätverksfördröjning, så att webbläsaren måste rapportera
  tid till huvudenheten eller micken).
- Latenskompensation för mikrofon och ljud (högtalare → rum → mikrofon).
- Flera mikrofoner samtidigt (duett), parning, batteritid och laddning.
- Pitch-detektion på S3 (t.ex. autokorrelation/YIN) och brusundertryckning med högtalarljud i rummet.
- Mickens skärm: poäng, nuvarande text och nästa rad.
- Poängprotokoll och resultatvisning på huvudenheten och i webben.

Se även [Supernova Studio](SUPERNOVA_STUDIO_PLAN.md) och [Karaoke](MUSIC_KARAOKE_PLAN.md).

## Tidsfördriv

Hitori finns sedan v0.26.70. Patiens finns sedan v0.26.76. Färgsortering finns sedan v0.26.78. Planerade i ordning:  att välja bland färgsortering
(Magic Sort-stil, med Hanoi-inspirerade varianter), Nonogram, Lights Out, Flow Free, Sokoban,
Minesweeper, Kakuro, Futoshiki, Binairo och Mastermind.
