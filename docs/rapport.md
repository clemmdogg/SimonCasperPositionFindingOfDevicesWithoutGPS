# Positionsbestemmelse uden GPS – rapport (udkast)

Udkast, 4. december 2026

## Indledning

Vi har bygget et system, der finder mobiltelefoners position i et lokale på 4 x 4 m med ca. 0,5-1 m nøjagtighed, uden GPS og uden en app på telefonen. Positionen beregnes ud fra signalstyrken (RSSI) af de WiFi-pakker, telefonerne alligevel sender. Resultatet gemmes til statistik og vises live på en 8x8 LED-matrix.

Opgaven er undersøgende: vi har både skullet finde ud af, hvad der kan lade sig gøre, og kode en løsning. Rapporten har to dele:

- **Del 1 – IoT:** fire ESP32-ankre og en ESP32-gateway, der måler, beregner og sender positioner over MQTT, samt datasikkerhed.
- **Del 2 – Linux embedded:** en Raspberry Pi med Sense HAT, der er MQTT-broker og viser data. Programmerne opfylder kravene til kommandolinje, signaler, services, Makefile, man page og joystick.

Al kode, opsætningsvejledninger og logbog ligger i projektets git-repo. Rapporten henviser til [arkitektur.md](arkitektur.md), [datasikkerhed.md](datasikkerhed.md) og [logbogen](../log/) for detaljer.

**Åbent spørgsmål:** gruppens navne, hold og afleveringsdato skal indsættes.

## Del 1: Systemets opbygning

Systemet består af fem ESP32'er og en Raspberry Pi. Fire ESP32'er står i hjørnerne som **ankre** og lytter efter WiFi-pakker. Den femte er **gateway**: den samler målingerne, beregner positionen og sender den til Pi'en. Pi'en er MQTT-broker og tidsserver, gemmer data og viser dem.

```
 Telefoner (WiFi-pakker til routeren)
        │  RSSI
        ▼
 Anker 1-4 ──ESP-NOW (krypteret)──► Gateway ──MQTT/TLS──► Raspberry Pi (Mosquitto)
 (sniffer MAC + RSSI)               MAC → tilfældigt id    ├─► CSV-log (én fil pr. dag)
                                    median, position       └─► Sense HAT 8x8
                                         ▲
                                         └── NTP-tid (chrony) fra Pi'en
```

Ankrene sender MAC og RSSI krypteret til gatewayen. Kun tilfældigt id, tid og position går videre til Pi'en, hvor Mosquitto fordeler data til CSV-loggen og displayet.

Hvert teknologivalg er truffet ud fra et konkret problem:

| Valg | Hvorfor | Fravalgt |
| --- | --- | --- |
| WiFi-RSSI fra pakker, telefonen selv sender | Kræver intet af telefonen | Wi-Fi FTM (mere præcis, men understøttes ikke af den klassiske ESP32), BLE, fingerprinting (stor opmåling) |
| BSSID-filter | Kun telefoner på vores eget netværk registreres | At registrere alle i rækkevidde |
| ESP-NOW, krypteret (AES/CCMP) | Små beskeder direkte mellem ESP32'er, ingen router | ESP-MESH, MQTT direkte fra ankrene (ville sende MAC-adresser over netværket) |
| Mindste kvadraters trilateration | Bruger alle fire afstande og giver et fejlmål | Vægtet centroide (simpel, men trækker mod midten; bruges som reserve) |
| MQTT over TLS | Nye modtagere kan abonnere uden at ændre gatewayen; TLS beskytter mod aflytning og falsk server | HTTP (gatewayen skal kende alle modtagere) |
| Raspberry Pi med Mosquitto, chrony og mDNS | Egen broker og tidsserver; Pi'en findes på navnet `simoncasper-pi.local`, selvom IP'en skifter | Lærerens server (gav problemer, da netværket ændrede sig) |

Et vigtigt krav følger af hardwaren: ESP32 har kun én radio. Sniffing, ESP-NOW og gatewayens WiFi-forbindelse skal derfor være på **samme kanal** som routeren. Ankrene finder kanalen automatisk ved at scanne efter netværket ved opstart.

## Del 1: Dataprocessen

En WiFi-pakke bliver til en position på ca. 1-3 sekunder gennem otte trin. MAC-adressen forsvinder allerede i trin 3:

1. **Opsamling (anker):** pakker sendt fra en telefon til vores router opfanges i promiscuous mode. MAC og RSSI aflæses.
2. **Sammenfatning (anker):** hvert sekund sendes gennemsnitlig RSSI og antal pakker pr. MAC krypteret til gatewayen.
3. **Pseudonymisering (gateway):** MAC'en erstattes af et tilfældigt id fra `esp_random()`. Koblingen findes kun i RAM og slettes efter 10 min uden aktivitet, ved midnat og ved genstart.
4. **Berigelse (gateway):** målinger fra de fire ankre samles pr. id. En median over 3 sekunder fjerner udsving. Tidsstempel (UTC fra Pi'ens NTP) og antal ankre tilføjes.
5. **Beregning (gateway):** RSSI omregnes til afstand pr. anker, og positionen findes med mindste kvadrater (mindst 3 ankre).
6. **Filter (gateway):** positionen sendes kun, hvis den er højst 0,5 m uden for kvadratet, fejlen er højst 1 m, og nærmeste anker er højst 4 m væk.
7. **Overførsel:** MQTT over TLS til `.../lokale1/position` som JSON: `{"id","ts","x","y","anchors","err"}`.
8. **Lagring og visning (Pi):** én CSV-fil pr. dag til statistik, og en lampe på Sense HAT'en pr. telefon.

Afstanden beregnes med log-distance path loss-modellen, hvor A er RSSI ved 1 m, og n er hvor hurtigt signalet aftager:

```math
d = 10^{\frac{A - RSSI}{10 \cdot n}}
```

Positionsfilteret blev tilføjet efter et forsøg, hvor en telefon 4 m uden for kvadratet blev vist næsten midt i det. Uden filteret trækker beregningen usikre positioner ind mod midten.

## Del 1: Forsøg og kalibrering

Den bedste kalibrering fik vi ved at måle midt i kvadratet frem for ved 1 m: telefonen i midten blev derefter placeret 0,5 m fra den rigtige position med en beregnet fejl på 0,09 m. Vi nåede dertil gennem tre forsøg, der hver afslørede et nyt problem:

| Forsøg | Hvad vi gjorde | Hvad vi fandt |
| --- | --- | --- |
| 2 (02-12) | 10 målinger ved 0,5 m og 1 m fra anker 1 | 1 m: −56 dBm. 0,5 m var *svagere* (−63 dBm), så n kunne ikke beregnes. n = 2,7 blev antaget |
| 3 (03-12) | 1 m-måling fra hvert anker, 3 m fra anker 1 | Op til 12 dB forskel mellem ankrene ved samme afstand. Med n = 1,89 blev afstandene alt for lange, og alle positioner blev afvist |
| 4 (04-12) | Telefonen midt i kvadratet, 2,83 m fra alle ankre | RSSI −60, −55, −47 og −46 dBm. 1 m-værdierne gav n mellem 1,1 og 4,9, hvilket ikke giver fysisk mening |

I forsøg 4 valgte vi en fælles n = 3,0 og beregnede hvert ankers A, så midten giver præcis 2,83 m: A = RSSI(midte) + 13,6. Det kalibrerer ved den afstand, systemet faktisk bruges på, og udligner forskellen mellem ankrene.

**Hvad vi lærte:** RSSI svinger 1-3 dB, selv når telefonen ligger stille, og telefonens retning, kroppe og møbler ændrer den med flere dB. Tæt på ankeret er målingen upålidelig. 3 dB svarer til ca. 25 % fejl i afstanden, så omkring 0,5-1 m er grænsen for nøjagtigheden i vores opstilling.

Undervejs fandt vi også en fejl, der var svær at se: et anker var udskiftet med et andet board. Gatewayen kender kun de registrerede MAC-adresser, og krypteret ESP-NOW fra en ukendt afsender kasseres uden fejlbesked, selvom radioen kvitterer.

**Mangler:** forsøg 5, en nøjagtighedstest på et gitter af kendte punkter, hvor de to positionsmetoder sammenlignes.

## Del 1: Datasikkerhed

Systemet behandler persondata: en MAC-adresse identificerer en telefon og dermed dens ejer, og positioner med tidsstempel er lokaliseringsdata (GDPR art. 4). Vores strategi er derfor at fjerne MAC-adressen tidligst muligt og gemme mindst muligt.

**Tilfældige id'er frem for hashing.** Vi overvejede først at hashe MAC-adressen. Men der findes så få mulige MAC-adresser, at man kan prøve dem alle og finde tilbage. Et tilfældigt id har ingen forbindelse til MAC'en. Når koblingen i gatewayens RAM er slettet, er de gemte data reelt anonyme.

**Berigelse gør data mere personlige.** En enkelt RSSI-måling siger næsten intet. Med position og tidsstempel ved man, hvor og hvornår nogen var. Med samme id over tid bliver det en rute, og koblet med fx et skema kan id'et ofte føres tilbage til en person. Derfor skifter id'et efter 10 minutter uden aktivitet og senest ved midnat.

| Data | Opbevares |
| --- | --- |
| MAC i ankeret | Højst 1 sekund |
| Koblingen MAC → id i gatewayen | 10 min uden aktivitet, slettes ved midnat og genstart |
| MQTT-beskeder | Gemmes ikke af brokeren |
| CSV-filer (id, tid, position) | 30 dage, slettes automatisk |

**Beskyttelse:**

- Ankrene sender MAC-adresser krypteret med ESP-NOW (AES/CCMP). Ukrypteret ville systemet selv udsende alle telefoner i lokalet.
- MQTT kører over TLS 1.2 med egen CA, og gatewayen tjekker serverens certifikat (beskytter mod falsk server).
- Brokeren kræver login, og hver bruger har kun de rettigheder, den skal bruge (ACL). Gatewayen kan kun skrive, programmerne på Pi'en kun læse.
- Hemmeligheder (`secrets.h`, `config.toml`, private nøgler) er ikke i git.
- Under forsøgene brugte vi en whitelist, så kun vores egne telefoner blev behandlet.

**Svagheder, vi kender:** ESP32'ernes flash og Pi'ens SD-kort er ikke krypteret, så den, der stjæler en enhed, kan læse nøgler eller CSV-filer. I drift uden whitelist registreres alle telefoner på netværket, og de registrerede skal informeres, fx med et skilt ved lokalet (GDPR art. 13).

## Del 2: Linux embedded på Raspberry Pi

I stedet for Sense HAT'ens egne sensorer viser vores Python-app data fra IoT-projektet: den abonnerer på MQTT og viser telefonernes positioner på 8x8 LED-matricen. Vi har selv installeret og konfigureret brokeren (Mosquitto) på Pi'en.

På Pi'en kører fire services:

| Service | Program | Opgave |
| --- | --- | --- |
| `mosquitto` | Mosquitto (konfigureret) | MQTT-broker, TLS på port 8883, login og ACL |
| `chrony` | chrony (konfigureret) | NTP-tid til gatewayen |
| `positioning-display` | `sense_display.py` (eget) | Viser data på Sense HAT, styres med joysticket |
| `positioning-csv` | `csv_logger.py` (eget) | Gemmer positioner i en CSV-fil pr. dag |

Opgaven tillod ét eller to programmer. Vi valgte varianten **ét program**: displayet abonnerer selv på MQTT og viser data. CSV-loggeren er en ekstra, uafhængig service ved siden af. Så kører den ene videre, hvis den anden går ned. Begge afhænger af brokeren, og den afhængighed er beskrevet i systemd.

Displayet har tre visninger fra to topics:

- **position** (`.../position`): hver telefon tænder lampen i sit felt på 0,5 x 0,5 m. Grøn = 1 telefon, gul = 2, rød = 3 eller flere.
- **ankre** (`.../status`): de fire hjørner viser, om hvert anker er hørt for nylig (grøn/rød).
- **antal** (`.../status`): antal telefoner, gatewayen hører lige nu, som tal.

Et rødt X over hele skærmen betyder, at der ikke er hørt fra gatewayen i 90 sekunder. Fælles kode (konfiguration, MQTT og læsning af beskeder) ligger i `common.py`, så hvert program er kort og gør én ting.

## Del 2: De syv krav

Alle syv krav er opfyldt i begge programmer. Tabellen viser løsningen og en kommando, der demonstrerer den:

| Krav | Løsning | Demonstration |
| --- | --- | --- |
| 1. Startes ved navn | Shebang `#!/usr/bin/env python3`, execute-ret og et link i `/usr/local/bin` | `positioning-display` |
| 2. Kill-signaler | `SIGTERM` og `SIGINT` fanges. Displayet skriver "Stop" og slukker LED'erne | Ctrl+C eller `systemctl stop positioning-display` |
| 3. Service | systemd-unit med `Requires=`, `After=` og `Wants=` | `make status` |
| 4. Parametre | `argparse`: `-t position\|ankre\|antal`, `-r`, `-c`, `--timeout`. Ugyldig værdi giver fejl og exit-kode 2 | `positioning-display -t foo` |
| 5. Makefile | `all`, `broker`, `ntp`, `install`, `start`, `stop`, `restart`, `status`, `uninstall`, `demo` | `sudo make all` |
| 6. Man page | Skrevet i troff, installeres i `/usr/local/share/man/man1` | `man positioning-display` |
| 7. Joystick | Midterknap skifter visning. Op/højre/ned/venstre drejer 0/90/180/270° | Tryk på joysticket |

**Signaler.** Signal-handleren sætter kun et flag, så hovedløkken slutter pænt, og oprydningen sker ét sted: MQTT afbrydes, "Stop" vises, og LED'erne slukkes. Det er sikrere end at rydde op inde i handleren, der kan afbryde programmet hvor som helst. `SIGKILL` kan ikke fanges; systemd sender det først efter `TimeoutStopSec=15`.

**systemd og init.d.** `Requires=mosquitto.service` betyder, at displayet ikke kan køre uden brokeren, og `After=` sørger for, at det starter efter den. `Wants=network-online.target` er en blød afhængighed. Forskellen på de to init-systemer:

| | init.d (SysV) | systemd |
| --- | --- | --- |
| Beskrivelse | Shell-script med start/stop skrevet i hånden | Deklarativ unit-fil: man beskriver *hvad*, ikke *hvordan* |
| Rækkefølge | Nummererede links i `/etc/rcN.d/`, én ad gangen | Afhængigheder, uafhængige services startes parallelt |
| Stop | Scriptet finder selv processen (PID-fil) | systemd kender processen og sender `SIGTERM` |
| Genstart ved fejl og log | Skal programmeres selv | `Restart=on-failure`; stdout havner i `journalctl` |

**Test uden IoT-delen.** `make demo` sender testdata med `mosquitto_pub`: en telefon, der går rundt langs kanten, en i midten og et anker, der skifter mellem hørt og ikke hørt. Programmerne er testet på PC med en simuleret Sense HAT (visninger, joystick, signaler og ugyldige parametre).

**Mangler:** test af Makefile, man pages og joystick på selve Pi'en.

## Konklusion og videre arbejde

Det kan lade sig gøre at finde telefoners position i et lokale med fem ESP32'er og WiFi-RSSI alene, med en nøjagtighed på omkring 0,5-1 m. Hele kæden virker: fra WiFi-pakke over krypteret ESP-NOW og MQTT/TLS til CSV-fil og LED-matrix. MAC-adresser forlader aldrig gatewayen.

RSSI er den største begrænsning. Signalet påvirkes af telefonens retning, kroppe og den enkelte ESP32, og kalibreringen gælder kun for den telefon, vi målte med. Bedre nøjagtighed kræver anden hardware (fx ESP32-S3 med Wi-Fi FTM) eller fingerprinting.

Linux-delen opfylder de syv krav. Opdelingen i små programmer med en fælles `common.py`, en Makefile og systemd gør systemet let at installere, genstarte og udbygge.

**Videre arbejde:**

- Forsøg 5: nøjagtighedstest på et gitter af kendte punkter, mindste kvadrater mod vægtet centroide.
- Kalibrering med flere telefoner og flere målepunkter.
- Før drift: nye ESP-NOW-nøgler, eget password pr. MQTT-bruger og information til de registrerede.
- Udbygning: flere ankre, flere lokaler (nyt topic) eller en database i stedet for CSV.
