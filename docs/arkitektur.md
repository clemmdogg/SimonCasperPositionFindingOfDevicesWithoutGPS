# Arkitektur, teknologier og dataproces

Systemet finder positionen af mobiltelefoner i et lokale uden GPS. Det sker ud fra signalstyrken (RSSI)
af de WiFi-pakker, telefonerne alligevel sender.

## Overblik

```
                    ┌─────────────── 4 x 4 m ───────────────┐
                    A4 (0,4)                          A3 (4,4)
                    │                                       │
   telefoner  ))) WiFi-pakker – opfanges af alle fire ankre  │
                    │                                       │
                    A1 (0,0)                          A2 (4,0)
                    └───────────────────────────────────────┘
                          │ ESP-NOW (krypteret, MAC + RSSI)
                          ▼
                    ESP32-gateway ── tilfældigt id, median, afstand, position
                          │ MQTT over TLS (id, tid, x, y) – WiFi
                          ▼
                    Raspberry Pi
                     ├─ Mosquitto (MQTT-broker, TLS, login, ACL)
                     ├─ chrony (NTP-tid til gatewayen)
                     ├─ positioning-csv     → CSV-fil pr. dag
                     └─ positioning-display → Sense HAT 8x8 LED
```

| Komponent | Hardware | Opgave |
|---|---|---|
| **Anker 1-4** | ESP32 DOIT devkit v1 | Lytter på WiFi-kanalen (promiscuous mode), måler RSSI pr. telefon og sender et gennemsnit pr. sekund til gatewayen |
| **Gateway** | ESP32 DOIT devkit v1 | Erstatter MAC med tilfældigt id, filtrerer målinger, beregner afstande og position, sender til MQTT |
| **Server** | Raspberry Pi + Sense HAT | MQTT-broker, tidsserver, lagring i CSV og visning på LED-matrix |

Koden ligger i ét repo (monorepo): `src/` og `include/` er ESP32-koden, `raspberrypi/` er Pi'en, og
`docs/dataformat.md` er "kontrakten" mellem dem (MQTT-topics og JSON-felter).

---

## Teknologier og valg

For hvert valg: hvad vi valgte, hvorfor, og hvad vi fravalgte.

### Måling: WiFi-RSSI fra pakker, telefonerne selv sender
- **Valgt:** ESP32 i *promiscuous mode* opfanger alle WiFi-pakker på kanalen og aflæser RSSI.
  Telefonen skal ikke have en app eller gøre noget særligt.
- **Fravalgt:**
  - *Wi-Fi Round-Trip-Time (FTM / 802.11mc)* måler afstand ud fra signalets løbetid og er meget
    mere præcis. Men den klassiske ESP32 understøtter det ikke (kun S2/S3/C3).
  - *Bluetooth (BLE)* ville kræve, at telefonen reklamerer via BLE. Det gør telefoner kun i bestemte
    situationer, og BLE-adresser skifter endnu oftere.
  - *Fingerprinting* (et "kort" over RSSI målt på mange kendte punkter) er ofte mere præcist, men kræver
    en stor opmåling af lokalet og skal laves om, hver gang noget flyttes.
- **Begrænsning:** ESP32 kan kun 2,4 GHz. Telefoner på 5 GHz ses ikke.

### Kun vores eget netværk: BSSID-filter
Snifferen hører alt på kanalen. Den bruger kun pakker, som en klient sender **til vores router**
(routerens MAC = BSSID). Pakker fra routeren selv, beacons, multicast og vores egne ESP32'er sorteres fra.
Routerens BSSID og kanal findes automatisk ved opstart ved at scanne efter `WIFI_SSID`.
Det begrænser også, hvem der registreres (se [datasikkerhed.md](datasikkerhed.md)).

### Kommunikation anker → gateway: ESP-NOW (krypteret)
- **Valgt:** ESP-NOW. Små beskeder (≤ 250 bytes) direkte mellem ESP32'er, lav forsinkelse og ingen
  router. Krypteret med AES (CCMP) via PMK/LMK-nøgler, og gatewayen tager kun imod beskeder fra
  de fire kendte ankre.
- **Fravalgt:**
  - *ESP-MESH* er unødvendigt i ét lokale.
  - *MQTT direkte fra hvert anker* ville sende rå MAC-adresser over netværket og gøre broker og
    lagring mere komplicerede.
- **Krav, der følger af valget:** ESP32 har kun én radio. Sniffing, ESP-NOW og gatewayens
  WiFi-forbindelse skal derfor være på **samme kanal** som routeren.

### Afstand: log-distance path loss-modellen
```
RSSI = A − 10 · n · log10(d)    ⇔    d = 10^((A − RSSI) / (10 · n))
```
`A` er RSSI ved 1 m, og `n` siger, hvor hurtigt signalet aftager (2 i frit rum, 3-4 indendørs).
Begge er kalibreret **pr. anker**, fordi ESP32'erne var forskellige i forsøgene (op til 12 dB).
Kalibreringen er beskrevet i `include/config.h` og i logbogen (02-12, 03-12, 04-12).

### Position: mindste kvadraters trilateration
- **Valgt:** Afstandene til de fire ankre giver fire cirkler. Ligningerne lineariseres og løses med
  mindste kvadraters metode. Med fire ankre er der én ligning mere end nødvendigt, og det giver et
  fejlmål (`err`, RMS i meter).
- **Alternativ i koden:** Vægtet centroide (gennemsnit af ankrenes placering, vægtet med 1/d²) er
  simplere og mere robust, men trækker positionen mod midten. Den kan vælges med `POSITION_METHOD`,
  og den bruges automatisk som reserve, hvis ligningssystemet ikke kan løses (f.eks. ankre på linje).
- **Filter:** En position sendes kun, hvis den er troværdig: højst 0,5 m uden for kvadratet,
  `err` ≤ 1 m og nærmeste anker ≤ 4 m. Ellers ville telefoner uden for lokalet blive vist inde i det.

### Gateway → server: MQTT over TLS
- **Valgt:** MQTT (publish/subscribe). Gatewayen behøver ikke at vide, hvem der bruger data.
  Nye modtagere (CSV, display, en database) abonnerer bare uden at ændre gatewayen.
- **TLS** (port 8883) med egen CA. Gatewayen tjekker serverens certifikat, så ingen kan udgive sig
  for at være serveren.
- **Fravalgt:**
  - *HTTP/REST* kræver, at gatewayen kender alle modtagere.
  - *Lærerens MQTT-server* var fin til start, men gav problemer, da netværket ændrede sig, og vi
    havde ingen kontrol over den.

### Server: Raspberry Pi
- **Mosquitto** som broker. Standard, let og kører som systemd-service.
- **chrony** som NTP-server. Gatewayen får tiden fra Pi'en, så tidsstemplerne er rigtige.
- **mDNS** (`simoncasper-pi.local`). Pi'en får IP via DHCP som alle andre enheder, og gatewayen
  finder den på navnet. TLS-certifikatet er udstedt til navnet.
- **To programmer** (`positioning-csv` og `positioning-display`) som hver sin service. Går den ene
  ned, kører den anden videre.
- **CSV** som lager. Simpelt, kan åbnes i Excel/Python til statistik og kræver ingen database.
  Kan udskiftes (se nedenfor).

### Tid: UTC og ISO 8601
Alle tidsstempler er UTC (`2026-12-04T10:15:03Z`). Så undgås problemer med sommertid og tidszoner.
Gatewayen sender **ingen** positioner, før den har fået tid via NTP, for et forkert tidsstempel gør data
ubrugelige til statistik.

---

## Dataprocessen

| Trin | Hvor | Hvad sker der | Data ud |
|---|---|---|---|
| **1. Primær dataopsamling** | Anker | WiFi-pakker fra telefoner på vores netværk opfanges. RSSI og afsenderens MAC aflæses | MAC, RSSI pr. pakke |
| **2. Sammenfatning** | Anker | Hvert sekund: gennemsnitlig RSSI og antal pakker pr. MAC. Sendes krypteret til gatewayen | MAC, gns. RSSI, antal pakker |
| **3. Pseudonymisering** | Gateway | MAC erstattes af et **tilfældigt id** (`esp_random`). Koblingen MAC → id findes kun i RAM og slettes efter 10 min uden aktivitet, ved midnat og ved genstart | id, RSSI |
| **4. Berigelse** | Gateway | Målinger fra de fire ankre samles pr. id. **Median** over 3 sekunder fjerner udsving. Tidsstempel (UTC fra NTP) og antal ankre tilføjes | id, median-RSSI pr. anker, tid |
| **5. Beregning** | Gateway | RSSI → afstand pr. anker (kalibreret model) → position (mindste kvadrater) → fejlmål → filter | id, tid, x, y, antal ankre, err |
| **6. Overførsel** | Gateway → Pi | MQTT over TLS, QoS 1, én position pr. telefon pr. sekund | JSON på `.../position` |
| **7. Lagring** | Pi | `positioning-csv` skriver én række pr. position i en fil pr. dag. Filer ældre end 30 dage slettes | `positions-ÅÅÅÅ-MM-DD.csv` |
| **8. Visualisering** | Pi | `positioning-display` tænder LED'en i telefonens felt (0,5 x 0,5 m). Viser også ankerstatus og antal | Sense HAT |

Formatet for hver besked og CSV-kolonne står i [dataformat.md](dataformat.md).

**Hvorfor id'et og ikke MAC'en:** En hash af MAC-adressen kan regnes baglæns, fordi der er få mulige
MAC'er. Et tilfældigt id har ingen forbindelse til MAC'en. Når koblingen i gatewayens RAM er slettet,
kan ingen finde tilbage.

### Tidsforløb
- Ankrene sender hvert **1. sekund**.
- Gatewayen beregner positioner hvert **1. sekund** ud fra målinger fra de sidste **3 sekunder**.
- En position kræver mindst **3 ankre**.
- Gatewayen sender **status** hvert **30. sekund**: ankrenes alder, antal telefoner og antal afviste positioner.
- Displayet slukker en telefons lampe efter **5 sekunder** uden position og viser et rødt X efter
  **90 sekunder** uden noget fra gatewayen.

### Hvad kan gå galt, og hvordan ses det?
| Problem | Hvordan systemet håndterer/viser det |
|---|---|
| Et anker er slukket eller uden for rækkevidde | `anchor_age_s` i status, rødt hjørne i visningen `ankre`. Position beregnes stadig med 3 ankre |
| Telefonen er uden for kvadratet | Positionsfilteret afviser den, og `pos_rejected_*` tælles i status |
| Gatewayen mister WiFi/MQTT | Genforbinder automatisk hvert 5. sekund. Displayet viser rødt X |
| Ingen tid fra NTP | Ingen positioner sendes (et forkert tidsstempel er værre end ingen data) |
| Pi'en genstarter | Alle services starter selv igen (systemd) |

---

## Nøjagtighed og begrænsninger
- RSSI svinger nogle dB, selv når telefonen ligger stille. 3 dB svarer til ca. 25 % fejl i afstanden.
  I et 4 x 4 m kvadrat giver det en nøjagtighed på omkring **0,5-1 m**, hvilket passer med Sense HAT'ens
  felter på 0,5 m.
- **Telefonens retning, kroppe og møbler** ændrer RSSI med flere dB (målt i forsøgene).
- **Forskellige telefoner** sender med forskellig styrke. Kalibreringen er lavet med én telefon.
- Telefoner, der **sover**, sender få pakker og bliver derfor sjældent set.
- **MAC-randomisering:** telefoner bruger en privat MAC pr. netværk, og nogle skifter den jævnligt.
  Samme telefon kan derfor få flere id'er over tid.
- Kun telefoner på **vores netværk og 2,4 GHz** registreres.

---

## Programmering: overskuelighed, genbrug og udbygning

**ESP32-koden** er delt efter rolle:

```
src/common/    Kode til både anker og gateway: sniffer, routerscanning, ESP-NOW, MAC-hjælpere
src/anchor/    Ankerets hovedprogram (sniff → sammenfat → send)
src/gateway/   Gatewayens moduler – ét ansvar pr. fil:
               network        WiFi, mDNS-opslag og NTP-tid
               id_registry    MAC → tilfældigt id
               measurement_store  Målinger pr. enhed og anker, median
               distance_model RSSI → afstand
               positioning    Vægtet centroide og mindste kvadrater
               mqtt_publisher MQTT over TLS
include/       config.h (indstillinger), secrets.h (hemmeligheder), messages.h (ESP-NOW-format)
```

Rolle og anker-nummer sættes i `platformio.ini`, så det **samme program** bruges på alle fire ankre.

**Pi-koden:** `common.py` har den fælles del (konfiguration, MQTT og læsning af beskeder). Hvert program
er kort og gør én ting.

### Udskiftning og udbygning

| Ønske | Hvad skal ændres |
|---|---|
| Andet lokale/størrelse | `AREA_WIDTH_M`, `AREA_HEIGHT_M` og ankrenes `x`, `y` i `config.h`. `area_width_m`/`area_height_m` i `config.toml` |
| Flere ankre (f.eks. 6) | Ny `[env:anchor5]` i `platformio.ini`, ny linje i `ANCHORS`. Positionsberegningen virker med vilkårligt mange ankre (ESP-NOW tillader som standard højst 6 krypterede forbindelser pr. gateway) |
| Anden positionsmetode | Ny funktion i `src/gateway/positioning.cpp` og en værdi i `PositionMethod` |
| Bedre afstandsmodel | Kun `src/gateway/distance_model.h` |
| BLE i stedet for/ud over WiFi | Ny sniffer i `src/common/` med samme output (MAC + RSSI). Resten er uændret |
| Andet lokale/flere lokaler | Nyt topic (`.../lokale2/...`) i `config.h`. Pi-programmerne abonnerer på et andet topic med `-t` |
| Database i stedet for CSV | Udskift `CsvLogger` i `csv_logger.py`. MQTT-delen er uændret |
| Ny modtager (heatmap, web) | Nyt script der bruger `common.create_client()`, ny MQTT-bruger med læseret i ACL'en |
| Anden broker | `MQTT_HOST`, `MQTT_PORT` og `MQTT_CA_CERT` i `secrets.h`. `host`/`port` i `config.toml` |

---

## Krav til datalagringen

For at lagringen virker, skal:

- **Tiden være rigtig.** CSV-filerne navngives efter dato (UTC) i positionens tidsstempel. Pi'en har intet
  batteriur, så den skal have internet ved opstart (eller et RTC-modul). Gatewayen får tid fra Pi'en.
- **Mappen være skrivbar** for servicens bruger. systemd opretter `/var/lib/positioning` automatisk
  (`StateDirectory=`).
- **Der være plads nok.** En række fylder ca. 55 bytes. Én telefon i kvadratet hele døgnet giver
  86.400 rækker ≈ **4,7 MB pr. dag**. 10 telefoner i 30 dage ≈ 1,4 GB. I praksis er det langt mindre,
  fordi telefoner kun logges, mens de er i kvadratet.
- **Brokeren køre**, før programmerne starter (`Requires=mosquitto.service`).
- **Login og ACL passe.** Brugeren `logger` skal have læseret til `.../position`.

Filerne har én række pr. måling med faste kolonner (`id,ts,x,y,anchors,err`), UTF-8 og UTC. De kan læses
direkte med f.eks. `pandas.read_csv()` til statistik.
