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
// Hvor ofte ankeret skriver en oversigt over sete enheder til Serial (forsøg 1).
constexpr uint32_t SNIFFER_REPORT_INTERVAL_MS = 1000;
// Maks antal forskellige enheder ankeret holder styr på pr. rapportinterval.
constexpr uint8_t  SNIFFER_MAX_DEVICES = 32;

// ---------- Område og ankre ----------
// Koordinatsystem i meter. (0,0) = anker 1's hjørne.
constexpr float AREA_WIDTH_M  = 6.0f;   // x-retning
constexpr float AREA_HEIGHT_M = 4.0f;   // y-retning

struct AnchorPosition {
    uint8_t id;
    float x;
    float y;
};

constexpr uint8_t ANCHOR_COUNT = 4;
constexpr AnchorPosition ANCHORS[ANCHOR_COUNT] = {
    {1, 0.0f,          0.0f},
    {2, AREA_WIDTH_M,  0.0f},
    {3, AREA_WIDTH_M,  AREA_HEIGHT_M},
    {4, 0.0f,          AREA_HEIGHT_M},
};

// ---------- ESP-NOW ----------
// Gatewayens MAC-adresse (WiFi STA). Aflæses ved at starte gatewayen og læse Serial.
constexpr uint8_t GATEWAY_MAC[6] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

// ---------- Afstandsmodel (log-distance path loss) ----------
// d = 10 ^ ((RSSI_AT_1M - rssi) / (10 * PATH_LOSS_EXPONENT))
// Kalibreres ved forsøg 2 (måling ved kendte afstande).
constexpr float RSSI_AT_1M         = -45.0f;  // A: RSSI målt ved 1 m
constexpr float PATH_LOSS_EXPONENT = 2.5f;    // n: ca. 2 (frit rum) til 4 (mange forhindringer)

// ---------- Filtrering og beregning ----------
constexpr uint32_t RSSI_WINDOW_MS     = 3000;  // Målinger inden for dette vindue samles
constexpr int8_t   RSSI_MIN_DBM       = -90;   // Svagere målinger ignoreres
constexpr uint8_t  MIN_ANCHORS_FOR_FIX = 3;    // Mindst så mange ankre før position beregnes

// ---------- Id-registry (MAC -> tilfældigt id) ----------
// Den rå MAC findes kun i gatewayens RAM og slettes efter udløb.
constexpr uint32_t ID_EXPIRY_MS      = 10UL * 60UL * 1000UL;  // Slet id efter 10 min inaktivitet
constexpr uint16_t ID_REGISTRY_MAX   = 200;                   // Maks antal samtidige enheder
constexpr bool     ID_ROTATE_DAILY   = true;                  // Nulstil hele tabellen ved midnat (UTC)

// ---------- Whitelist (valgfri, til test) ----------
// false = alle enheder på kanalen registreres (normal drift).
// true  = kun MAC-adresserne i WHITELIST_MACS (secrets.h) behandles, f.eks. ved kalibrering
//         med egne telefoner, så andres enheder ikke forstyrrer målingerne.
constexpr bool USE_WHITELIST = false;

// ---------- MQTT ----------
constexpr const char* MQTT_CLIENT_ID      = "positioning-gateway";
constexpr const char* MQTT_TOPIC_POSITION = "positioning/lokale1/position";
constexpr const char* MQTT_TOPIC_RAW      = "positioning/lokale1/raw";   // Debug: RSSI pr. anker
constexpr uint8_t     MQTT_QOS            = 1;

// ---------- Tid (NTP) ----------
constexpr const char* NTP_SERVER = "pool.ntp.org";
// Tidsstempler sendes altid i UTC (ISO 8601), så ingen tidszone her.
