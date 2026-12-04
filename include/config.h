/**
 * config.h – Central konfiguration for hele opstillingen.
 *
 * Her ligger alt der IKKE er hemmeligt: kanal, områdets størrelse,
 * ankrenes placering, kalibrering af afstandsmodellen, MQTT-topics osv.
 * Hemmeligheder (WiFi-password, MQTT-login, krypteringsnøgler) ligger i secrets.h.
 *
 * NODE_ID og ROLE_* sættes af platformio.ini pr. build-environment.
 */
#pragma once

#include <stdint.h>

// ---------- Hemmeligheder ----------
#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Mangler include/secrets.h - kopier include/secrets.example.h til include/secrets.h og udfyld den."
#endif

#ifndef NODE_ID
#error "NODE_ID er ikke sat - byg med et environment fra platformio.ini (f.eks. -e anchor1)."
#endif

// ---------- Debug ----------
// true = skriv ekstra info (inkl. rå MAC-adresser) til Serial. SKAL være false i drift.
constexpr bool DEBUG_LOG = true;
constexpr uint32_t SERIAL_BAUD = 115200;

// ---------- WiFi-kanal ----------
// Sniffing, ESP-NOW og routerforbindelsen deler én radio og skal bruge samme kanal.
// 0 = automatisk: kanalen findes ved at scanne efter WIFI_SSID.
// 1-13 = fast kanal (skal være den kanal routeren kører på).
constexpr uint8_t WIFI_CHANNEL = 0;

// ---------- Sniffer / BSSID-filter ----------
// true = kun klienter på routerens netværk registreres (ikke naboens netværk eller
//        forbipasserende telefoner, der kun sender probe requests).
constexpr bool FILTER_BY_BSSID = true;
// Routerens BSSID (MAC). Alle nuller = automatisk: det stærkeste AP med WIFI_SSID bruges.
// Sæt den fast hvis der er flere AP'er med samme SSID (f.eks. på skolens net).
constexpr uint8_t ROUTER_BSSID[6] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
// Hvor ofte ankeret sender sine målinger til gatewayen (og skriver oversigt til Serial ved DEBUG_LOG).
// RSSI midles over intervallet.
constexpr uint32_t ANCHOR_SEND_INTERVAL_MS = 1000;
// Maks antal forskellige enheder ankeret holder styr på pr. interval.
constexpr uint8_t  SNIFFER_MAX_DEVICES = 64;

// ---------- Afstandsmodel (log-distance path loss) ----------
// RSSI = A - 10 * n * log10(d)   <=>   d = 10 ^ ((A - RSSI) / (10 * n))
//   A = RSSI målt ved 1 m, n = hvor hurtigt signalet aftager.
// Hvert anker har sit eget A og n i ANCHORS nedenfor (antenner og placering er ikke ens).
// Fælles standardværdier for ankre der ikke er kalibreret endnu:
//   Forsøg 2 (02-12-2026), anker 1: A MÅLT = -56 dBm (median af 10 ved 1 m).
//   n ANTAGET = 2,7 (typisk indendørs) – målingen ved 0,5 m kunne ikke bruges.
// Beregning af n ud fra to målinger: n = (RSSI(1 m) - RSSI(3 m)) / 4,77
constexpr float RSSI_AT_1M         = -56.0f;  // A (standard)
constexpr float PATH_LOSS_EXPONENT = 2.7f;    // n (standard): ca. 2 (frit rum) til 4 (mange forhindringer)

// Afstande over denne grænse beskæres (meget svage signaler giver urealistisk store afstande).
constexpr float DISTANCE_MAX_M = 15.0f;

// ---------- Område og ankre ----------
// Koordinatsystem i meter. (0,0) = anker 1's hjørne.
//
//   y  A4 (0,4) ───── A3 (4,4)
//      │                  │
//      A1 (0,0) ───── A2 (4,0)   x
constexpr float AREA_WIDTH_M  = 4.0f;   // x-retning
constexpr float AREA_HEIGHT_M = 4.0f;   // y-retning

struct AnchorConfig {
    uint8_t id;           // = NODE_ID i platformio.ini (anchor1 -> 1 osv.)
    uint8_t mac[6];       // Ankerets MAC (STA) – aflæses i Serial ved opstart ("MAC (STA)")
    float   x;            // Placering i meter
    float   y;
    float   rssiAt1m;     // A for dette anker (dBm)
    float   pathLossExp;  // n for dette anker
};

// Gatewayen skal kende ankrenes MAC for at kunne modtage krypteret ESP-NOW,
// og den afviser beskeder fra ukendte afsendere.
// Kalibrering (04-12-2026): telefonen midt i kvadratet (2, 2) = 2,83 m fra alle ankre.
//   Median-RSSI i midten:  A1 -60, A2 -55, A3 -47, A4 -46 dBm
//   n = 3,0 for alle (typisk indendørs; gennemsnittet af målingerne gav ca. 3,0).
//   A beregnes, så midten giver præcis 2,83 m:  A = RSSI(midte) + 10 · 3,0 · log10(2,83) = RSSI + 13,6
// Hvorfor ikke 1 m-målingerne (A1 -38, A2 -39, A3 -42, A4 -34)? De gav n fra 1,1 til 4,9 for de
// fire ankre - ikke fysisk muligt. Én måling tæt på ankeret er for følsom for telefonens retning.
// Tidligere (03-12): A1 (gammelt board CC:DB:A7:1D:FD:FC) -48, A2 -37, A3 -43, A4 -36, n = 1,89.
constexpr uint8_t ANCHOR_COUNT = 4;
constexpr AnchorConfig ANCHORS[ANCHOR_COUNT] = {
    //    MAC                                      x              y              A        n
    {1, {0xEC, 0x64, 0xC9, 0x85, 0xE2, 0x14}, 0.0f,          0.0f,          -46.4f,  3.0f},
    {2, {0x08, 0xB6, 0x1F, 0xF2, 0x52, 0x68}, AREA_WIDTH_M,  0.0f,          -41.4f,  3.0f},
    {3, {0xEC, 0x64, 0xC9, 0x85, 0x9C, 0xB8}, AREA_WIDTH_M,  AREA_HEIGHT_M, -33.4f,  3.0f},
    {4, {0xE8, 0x6B, 0xEA, 0xD4, 0x30, 0x34}, 0.0f,          AREA_HEIGHT_M, -32.4f,  3.0f},
};

// ---------- ESP-NOW ----------
// Gatewayens MAC-adresse (WiFi STA). Aflæses ved at starte gatewayen og læse Serial.
constexpr uint8_t GATEWAY_MAC[6] = {0x0C, 0x8B, 0x95, 0x74, 0x16, 0x28};
// true = beskeder krypteres med ESPNOW_PMK/ESPNOW_LMK (secrets.h). Skal være true i drift,
// fordi beskederne indeholder rå MAC-adresser. false kun til fejlsøgning.
constexpr bool ESPNOW_USE_ENCRYPTION = true;

// ---------- Filtrering og beregning ----------
constexpr uint32_t RSSI_WINDOW_MS     = 3000;  // Målinger inden for dette vindue samles (median)
constexpr int8_t   RSSI_MIN_DBM       = -90;   // Svagere målinger ignoreres
constexpr uint8_t  MIN_ANCHORS_FOR_FIX = 3;    // Mindst så mange ankre før position beregnes

// Metode til positionsberegning:
//   WeightedCentroid – vægtet gennemsnit af ankrenes placering (vægt 1/d²). Simpel og robust,
//                      men kan aldrig give et punkt uden for ankrenes "firkant".
//   LeastSquares     – trilateration: cirkelligningerne lineariseres og løses med mindste
//                      kvadraters metode. Mere præcis med gode afstande, mere følsom for støj.
enum class PositionMethod { WeightedCentroid, LeastSquares };
constexpr PositionMethod POSITION_METHOD = PositionMethod::LeastSquares;

// ---------- Filter: afvis usikre positioner ----------
// RSSI-trilateration kan ikke afgøre OM en enhed er i området – en telefon langt udenfor
// ender typisk nær midten (målt 03-12-2026: telefon 4 m udenfor gav (2.07, 1.93), err 1.66 m).
// Positioner der bryder en af reglerne sendes ikke til MQTT (tælles i status).
constexpr bool   POSITION_FILTER_ENABLED     = true;
// 1) Den ubeskårne position ligger mere end dette uden for området (kun LeastSquares –
//    WeightedCentroid kan aldrig give en position uden for ankrenes firkant).
constexpr float  POSITION_MAX_OUTSIDE_M      = 0.5f;
// 2) Målingerne modsiger hinanden: err (RMS-afvigelse) større end dette.
constexpr float  POSITION_MAX_ERROR_M        = 1.0f;
// 3) Enheden er langt fra alle ankre: afstanden til det NÆRMESTE anker er større end dette.
//    Bruger afstand (ikke rå RSSI), fordi ankrene måler op til 12 dB forskelligt.
//    Inde i 4x4 m er der højst 2,83 m til nærmeste anker (midten). Grænsen ligger over,
//    så udsving ikke afviser rigtige positioner.
constexpr float  POSITION_MAX_NEAREST_M      = 4.0f;

constexpr uint32_t POSITION_INTERVAL_MS    = 1000;  // Hvor ofte positioner beregnes og sendes
constexpr uint8_t  POSITION_MAX_DEVICES    = 64;    // Maks antal enheder der følges samtidig
constexpr uint8_t  RSSI_SAMPLES_PER_ANCHOR = 8;     // Målinger gemt pr. enhed pr. anker

// ---------- Id-registry (MAC -> tilfældigt id) ----------
// Den rå MAC findes kun i gatewayens RAM og slettes efter udløb.
constexpr uint32_t ID_EXPIRY_MS      = 10UL * 60UL * 1000UL;  // Slet id efter 10 min inaktivitet
constexpr uint16_t ID_REGISTRY_MAX   = 200;                   // Maks antal samtidige enheder
constexpr bool     ID_ROTATE_DAILY   = true;                  // Nulstil hele tabellen ved midnat (UTC)

// ---------- Whitelist (valgfri, til test) ----------
// false = alle enheder på kanalen registreres (normal drift).
// true  = kun MAC-adresserne i WHITELIST_MACS (secrets.h) behandles, f.eks. ved kalibrering
//         med egne telefoner, så andres enheder ikke forstyrrer målingerne.
constexpr bool USE_WHITELIST = true;

// ---------- MQTT ----------
constexpr const char* MQTT_CLIENT_ID      = "elever/casper/positioning-gateway";
constexpr const char* MQTT_TOPIC_POSITION = "elever/casper/positioning/lokale1/position";
constexpr const char* MQTT_TOPIC_RAW      = "elever/casper/positioning/lokale1/raw";   // Debug: RSSI pr. anker
constexpr const char* MQTT_TOPIC_STATUS   = "elever/casper/positioning/lokale1/status"; // Gatewayens livstegn
constexpr uint8_t     MQTT_QOS            = 1;
// true = krypteret forbindelse (TLS, normalt port 8883). false = ukrypteret (normalt port 1883).
// Med TLS bruges MQTT_CA_CERT fra secrets.h til at verificere serveren, hvis den er defineret.
constexpr bool        MQTT_USE_TLS        = true;
constexpr uint32_t    MQTT_RECONNECT_MS   = 5000;   // Ventetid mellem forbindelsesforsøg
constexpr uint32_t    MQTT_STATUS_INTERVAL_MS = 30000;  // Hvor ofte gatewayen sender status
constexpr uint16_t    MQTT_BUFFER_SIZE    = 1536;   // Maks størrelse på en MQTT-besked (bytes)
// true = gatewayen sender hver modtaget anker-besked til MQTT_TOPIC_RAW (med id, aldrig MAC).
// Bruges til kalibrering og fejlsøgning.
constexpr bool        MQTT_PUBLISH_RAW    = true;

// ---------- WiFi-forbindelse (gateway) ----------
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 20000;
// Gatewayens eget navn på netværket (DHCP og mDNS: positioning-gateway.local)
constexpr const char* GATEWAY_HOSTNAME = "positioning-gateway";

// ---------- Tid (NTP) ----------
// Raspberry Pi'en er både MQTT- og NTP-server (chrony), så samme adresse bruges til begge.
// Uden Pi'en kan den sættes til f.eks. "pool.ntp.org" (kræver internet).
constexpr const char* NTP_SERVER = MQTT_HOST;
constexpr uint32_t    NTP_TIMEOUT_MS = 10000;
// Tidsstempler sendes altid i UTC (ISO 8601), så ingen tidszone her.
