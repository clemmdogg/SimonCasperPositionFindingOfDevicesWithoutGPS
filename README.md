# Positionsbestemmelse uden GPS

Indendørs positionsbestemmelse af mobiltelefoner ud fra WiFi-signalstyrke (RSSI) med 5 ESP32'er:
4 ankre i hjørnerne og 1 gateway, der beregner positionen og sender den til MQTT.
En Raspberry Pi er MQTT-server (TLS) og NTP-server, gemmer positionerne i CSV-filer og
viser telefonerne på en Sense HAT (8x8 LED).

```
Anker 1-4 ──ESP-NOW (krypteret)──► Gateway ──MQTT/TLS──► Raspberry Pi ──► CSV-filer
(sniffer RSSI)                     (position)             (Mosquitto)  └─► Sense HAT 8x8
```

| Dokument | Indhold |
|---|---|
| Denne fil | ESP32'erne: opsætning, brug og konfiguration |
| [Rapport (PDF)](docs/Positionsbestemmelse%20uden%20GPS%20%E2%80%93%20rapport.pdf) | Rapporten: beslutninger, teknik, forsøg, datasikkerhed og Linux embedded |
| [raspberrypi/README.md](raspberrypi/README.md) | Raspberry Pi: broker, NTP, CSV-log, Sense HAT, Makefile |
| [docs/arkitektur.md](docs/arkitektur.md) | Arkitektur, teknologivalg, dataprocessen, udbygning, krav til datalagring |
| [docs/datasikkerhed.md](docs/datasikkerhed.md) | Persondata, GDPR, adgang og beskyttelse, kendte svagheder |
| [docs/dataformat.md](docs/dataformat.md) | MQTT-topics, JSON-felter og CSV-kolonner |
| [log/](log/) | Logbog med forsøg og beslutninger (én fil pr. dag) |

## Hardware

- 5 x ESP32 DOIT devkit v1 (4 ankre + 1 gateway) med USB-strømforsyning
- Raspberry Pi 3/4/5 med Sense HAT
- En WiFi-router på **2,4 GHz** (ESP32 kan ikke 5 GHz). Telefoner, der skal findes, skal være på samme netværk
- Software på PC'en: VS Code med PlatformIO

## Projektstruktur

```
platformio.ini            Build-environments: gateway, anchor1-4 (rolle og NODE_ID sættes her)
include/
  config.h                Al ikke-hemmelig konfiguration (område, ankre, kalibrering, filtre, MQTT-topics)
  secrets.example.h       Skabelon for hemmeligheder - kopieres til secrets.h
  secrets.h               Lokale hemmeligheder (WiFi, MQTT, CA-certifikat, ESP-NOW-nøgler) - committes IKKE
  messages.h              ESP-NOW-beskedformatet mellem anker og gateway
src/
  common/                 Kode til både anker og gateway (sniffer, routerscanning, ESP-NOW)
  anchor/                 Ankerets program
  gateway/                Gatewayens moduler (netværk, id'er, målinger, afstand, position, MQTT)
docs/                     Arkitektur, datasikkerhed og dataformat
log/                      Logbog
raspberrypi/              Pi'en: MQTT-broker, NTP, CSV-log og Sense HAT-visning
```

## Opsætning

### 1. Raspberry Pi først
Følg [raspberrypi/README.md](raspberrypi/README.md). Gatewayen skal bruge to ting derfra:
- **`MQTT_CA_CERT`**, som `make_certs.sh` udskriver
- **passwordet** til MQTT-brugeren `gateway`

### 2. Hemmeligheder
Kopier `include/secrets.example.h` til `include/secrets.h` og udfyld:

| Felt | Værdi |
|---|---|
| `WIFI_SSID`, `WIFI_PASSWORD` | Routerens 2,4 GHz-netværk |
| `MQTT_HOST`, `MQTT_PORT` | `"simoncasper-pi.local"`, `8883` |
| `MQTT_USER`, `MQTT_PASSWORD` | `"gateway"` og passwordet fra Pi'en |
| `MQTT_CA_CERT` | Blokken fra `make_certs.sh` |
| `ESPNOW_PMK`, `ESPNOW_LMK` | To **tilfældige** tekster på præcis 16 tegn. Samme på alle fem ESP32'er |
| `WHITELIST_MACS` | Kun hvis `USE_WHITELIST = true` (test/kalibrering) |

### 3. Mål området op
Placér ankrene i hjørnerne (set oppefra):
```
A4 (0, H)   A3 (W, H)
A1 (0, 0)   A2 (W, 0)
```
Ret `AREA_WIDTH_M`, `AREA_HEIGHT_M` og evt. ankrenes `x`, `y` i `ANCHORS` i `include/config.h`.

### 4. MAC-adresser
Gatewayen skal kende ankrenes MAC (for krypteret ESP-NOW), og ankrene skal kende gatewayens.
Hver ESP32 skriver sin MAC ved opstart, klar til at kopiere: `config.h:  {0x.., ...}`.

1. Upload gatewayen, og aflæs dens MAC: `pio run -e gateway -t upload -t monitor`
2. Sæt den i `GATEWAY_MAC` i `config.h`.
3. Upload hvert anker, og aflæs dets MAC:
   ```
   pio run -e anchor1 -t upload -t monitor
   pio run -e anchor2 -t upload -t monitor
   ...
   ```
4. Sæt MAC'erne i `ANCHORS` i `config.h`. **Rækkefølgen betyder noget:** første linje er A1 osv.
5. Upload gatewayen igen: `pio run -e gateway -t upload`

**Byttes en ESP32 ud**, skal dens nye MAC i `config.h`, og gatewayen skal uploades igen.
Ellers smider gatewayen beskederne væk uden fejl (se logbog 04-12).

WiFi-kanal og routerens BSSID findes **automatisk** ved opstart (`WIFI_CHANNEL = 0`).

### 5. Kalibrering
Afstandsmodellen `d = 10^((A − RSSI) / (10·n))` kalibreres **pr. anker** i `ANCHORS` (kolonnerne `A` og `n`):

1. Slå whitelisten til (`USE_WHITELIST = true`) med jeres telefon, og upload alle.
2. Læg telefonen præcis **midt i kvadratet**, og lad en video køre, så den sender mange pakker.
3. Aflæs median-RSSI for hvert anker (`.../raw` eller gatewayens Serial).
4. Brug `n = 3,0`, og beregn `A = RSSI(midte) + 10 · n · log10(afstand til midten)`.
   Ved 4 x 4 m er afstanden 2,83 m, så `A = RSSI + 13,6`.

Se logbogen 02-12, 03-12 og 04-12 for forsøgene og hvorfor vi endte med denne metode.

### 6. Før drift
| Indstilling | Under test | I drift |
|---|---|---|
| `USE_WHITELIST` | `true` (kun egne telefoner) | `false` (alle telefoner på netværket) |
| `DEBUG_LOG` | `true` | `false` (ellers skriver ankrene MAC-adresser til Serial) |
| `ESPNOW_PMK`/`LMK` | | Egne tilfældige nøgler |

Upload alle fem ESP32'er efter ændringerne.

## Brug

1. Tænd Raspberry Pi'en. Broker, NTP, CSV-log og display starter selv.
2. Tænd gatewayen. I Serial skal der stå:
   ```
   Server: simoncasper-pi.local = 10.x.x.x
   NTP: tid sat til ...
   MQTT: forbundet.
   ```
3. Tænd de fire ankre (rækkefølgen er ligegyldig).
4. Telefoner på netværket vises nu på Sense HAT'en og gemmes i CSV på Pi'en.

**Se data live** (fra PC eller Pi):
```bash
mosquitto_sub -h simoncasper-pi.local -p 8883 --cafile ca.crt -u admin -P '<password>' \
    -t 'elever/casper/positioning/#' -v
```

| Topic | Indhold |
|---|---|
| `.../lokale1/position` | `{"id","ts","x","y","anchors","err"}` – én pr. telefon pr. sekund |
| `.../lokale1/raw` | RSSI pr. anker pr. telefon (fejlsøgning og kalibrering) |
| `.../lokale1/status` | Gatewayens livstegn hvert 30. sekund (ankre, antal telefoner, afviste positioner) |

### Fejlsøgning
| Symptom | Tjek |
|---|---|
| Et anker mangler i `raw` / `anchor_age_s` er `-1` | Passer ankerets MAC med `ANCHORS` i `config.h`? Samme ESP-NOW-nøgler? Samme kanal? |
| Telefonen ses ikke | Er den på 2,4 GHz og på `WIFI_SSID`? Står den på whitelisten (hvis slået til)? Sender den (skærm tændt, video)? |
| Ingen `position`, men `raw` virker | Se `pos_rejected_*` i status. Er kalibreringen rigtig (afstande i gatewayens Serial)? Er tiden sat (NTP)? |
| `MQTT: fejl -2` / TLS-fejl | `MQTT_CA_CERT` og `MQTT_HOST` skal passe med certifikatet fra Pi'en |
| ESP32 starter i download-mode med Serial Monitor | `monitor_rts = 0` og `monitor_dtr = 0` er sat i `platformio.ini` |

## Konfiguration

| Hvad | Hvor |
|------|------|
| WiFi, MQTT-login og -adresse, CA-certifikat, ESP-NOW-nøgler, whitelist | `include/secrets.h` |
| Områdets mål, ankrenes placering, MAC og kalibrering (`ANCHORS`) | `include/config.h` |
| Positionsmetode og filter (`POSITION_METHOD`, `POSITION_MAX_*`) | `include/config.h` |
| Medianvindue, min. antal ankre, svageste RSSI | `include/config.h` |
| Udløb af id'er, MQTT-topics, status-interval, debug-log, whitelist til/fra | `include/config.h` |
| WiFi-kanal og routerens BSSID (standard: automatisk) | `include/config.h` |
| Enhedens rolle og `NODE_ID` | `platformio.ini` |
| Pi'en: broker, programmer, farver, slettefrist | `raspberrypi/` (se dens README) |

Udskiftning og udbygning af komponenter er beskrevet i [docs/arkitektur.md](docs/arkitektur.md#udskiftning-og-udbygning).
