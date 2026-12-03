# Positionsbestemmelse uden GPS

Indendørs positionsbestemmelse af mobilenheder ud fra WiFi-signalstyrke (RSSI) med 5 ESP32'er:
4 ankre i hjørnerne og 1 gateway, der beregner positionen og sender den til MQTT.
En Raspberry Pi er MQTT-server (TLS) og NTP-server, gemmer positionerne i CSV-filer og
viser telefonerne på en Sense HAT (8x8 LED).

```
Anker 1-4 ──ESP-NOW (krypteret)──► Gateway ──MQTT/TLS──► Raspberry Pi ──► CSV-filer
(sniffer RSSI)                     (position)             (Mosquitto)  └─► Sense HAT 8x8
```

| Del | Dokumentation |
|---|---|
| ESP32 (ankre og gateway) | Denne fil |
| Raspberry Pi (broker, NTP, CSV, Sense HAT) | [raspberrypi/README.md](raspberrypi/README.md) |
| Dataformat (topics, JSON, CSV) | [docs/dataformat.md](docs/dataformat.md) |

## Projektstruktur

```
platformio.ini            Build-environments: gateway, anchor1-4
include/
  config.h                Al ikke-hemmelig konfiguration (kanal, ankerplacering, kalibrering, MQTT-topics)
  secrets.example.h       Skabelon for hemmeligheder - kopieres til secrets.h
  secrets.h               Dine lokale hemmeligheder (WiFi, MQTT, ESP-NOW-nøgler) - committes IKKE
  node_info.h             Fælles hjælpefunktioner
src/
  common/                 Kode der bruges af både anker og gateway
  anchor/                 Kode kun til ankrene
  gateway/                Kode kun til gatewayen
log/                      Logbog (én fil pr. dag)
docs/dataformat.md        MQTT-topics, JSON-felter og CSV-kolonner (fælles for ESP32 og Pi)
raspberrypi/              MQTT-broker, NTP, CSV-log og Sense HAT-visning (se raspberrypi/README.md)
```

## Opsætning

1. Kopier `include/secrets.example.h` til `include/secrets.h` og udfyld WiFi, MQTT og ESP-NOW-nøgler.
2. Sæt `WIFI_CHANNEL` i `include/config.h` til den kanal, routeren kører på.
3. Mål området op, og ret `AREA_WIDTH_M`, `AREA_HEIGHT_M` og `ANCHORS` i `config.h`.
4. Upload til gatewayen, og aflæs dens MAC-adresse i Serial Monitor:
   ```
   pio run -e gateway -t upload -t monitor
   ```
5. Indsæt gatewayens MAC i `GATEWAY_MAC` i `config.h`.
6. Upload til hvert anker med det rigtige environment, og aflæs ankerets `MAC (STA)` i Serial Monitor:
   ```
   pio run -e anchor1 -t upload -t monitor
   pio run -e anchor2 -t upload -t monitor
   ...
   ```
7. Indsæt ankrenes MAC-adresser i `ANCHORS` i `config.h` (gatewayen afviser beskeder fra ukendte afsendere
   og skal kende ankrene for at kunne dekryptere ESP-NOW).
8. Upload gatewayen igen, så den får ankrenes MAC-adresser: `pio run -e gateway -t upload`.

Sæt ESP-NOW-nøglerne `ESPNOW_PMK` og `ESPNOW_LMK` i `secrets.h` (præcis 16 tegn hver) **før** der uploades.
Alle enheder skal have de samme nøgler.

## Konfiguration

| Hvad | Hvor |
|------|------|
| WiFi SSID/password, MQTT host/port/login, ESP-NOW-nøgler, whitelist | `include/secrets.h` |
| WiFi-kanal, områdets mål, ankrenes placering | `include/config.h` |
| Kalibrering af afstandsmodel (`RSSI_AT_1M`, `PATH_LOSS_EXPONENT`) | `include/config.h` |
| Udløb af id'er, MQTT-topics, debug-log | `include/config.h` |
| Enhedens rolle og `NODE_ID` | `platformio.ini` |
