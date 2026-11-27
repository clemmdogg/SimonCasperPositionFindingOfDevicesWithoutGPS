/**
 * Anker – placeres i et hjørne af området.
 *
 * Forsøg 1 (nu): Sniffe WiFi-pakker i promiscuous mode og vise RSSI pr. enhed i Serial.
 * Senere:        Sende {anker_id, mac, rssi} til gatewayen over krypteret ESP-NOW.
 *
 * Serial-output hvert SNIFFER_REPORT_INTERVAL_MS:
 *   MAC  R  pakker  gns. RSSI  min  max
 *   R = "*" hvis MAC'en er tilfældig/privat (locally administered bit).
 */
#include <Arduino.h>
#include <WiFi.h>

#include "config.h"
#include "mac_utils.h"
#include "node_info.h"
#include "router_discovery.h"
#include "sniffer.h"

namespace {

// ---------- Statistik pr. enhed i det aktuelle rapportinterval ----------
struct DeviceStats {
    uint8_t  mac[MAC_LEN];
    uint16_t packets;
    int32_t  rssiSum;
    int8_t   rssiMin;
    int8_t   rssiMax;
};

DeviceStats devices[SNIFFER_MAX_DEVICES];
uint8_t     deviceCount = 0;
uint32_t    devicesOverflow = 0;  // Pakker fra enheder der ikke var plads til i tabellen
uint32_t    lastReportMs = 0;

bool isWhitelisted(const uint8_t* mac) {
    for (uint8_t i = 0; i < WHITELIST_COUNT; i++) {
        if (macEquals(mac, WHITELIST_MACS[i])) return true;
    }
    return false;
}

void addMeasurement(const SniffedFrame& f) {
    for (uint8_t i = 0; i < deviceCount; i++) {
        DeviceStats& d = devices[i];
        if (macEquals(d.mac, f.mac)) {
            d.packets++;
            d.rssiSum += f.rssi;
            if (f.rssi < d.rssiMin) d.rssiMin = f.rssi;
            if (f.rssi > d.rssiMax) d.rssiMax = f.rssi;
            return;
        }
    }
    if (deviceCount >= SNIFFER_MAX_DEVICES) {
        devicesOverflow++;
        return;
    }
    DeviceStats& d = devices[deviceCount++];
    memcpy(d.mac, f.mac, MAC_LEN);
    d.packets = 1;
    d.rssiSum = f.rssi;
    d.rssiMin = f.rssi;
    d.rssiMax = f.rssi;
}

void printReport() {
    const SnifferStats s = snifferGetStats();
    Serial.printf("\n--- %lu ms | enheder: %u | pakker i alt: %lu, accepteret: %lu, tabt i kø: %lu ---\n",
                  millis(), deviceCount, s.received, s.accepted, s.dropped);

    for (uint8_t i = 0; i < deviceCount; i++) {
        const DeviceStats& d = devices[i];
        char macStr[18];
        if (DEBUG_LOG) {
            macToString(d.mac, macStr, sizeof(macStr));
        } else {
            // Uden debug vises kun de sidste to bytes, nok til at genkende egen telefon
            snprintf(macStr, sizeof(macStr), "xx:xx:xx:xx:%02x:%02x", d.mac[4], d.mac[5]);
        }
        Serial.printf("  %s %s  %4u pk  gns %6.1f dBm  min %4d  max %4d\n",
                      macStr, macIsRandomized(d.mac) ? "*" : " ", d.packets,
                      static_cast<float>(d.rssiSum) / d.packets, d.rssiMin, d.rssiMax);
    }
    if (devicesOverflow > 0) {
        Serial.printf("  (%lu pakker fra flere enheder end SNIFFER_MAX_DEVICES)\n", devicesOverflow);
    }

    deviceCount = 0;
    devicesOverflow = 0;
}

/// Stopper her for altid med en fejlbesked (konfigurationsfejl).
[[noreturn]] void halt(const char* message) {
    Serial.printf("FEJL: %s\n", message);
    while (true) delay(1000);
}

}  // namespace

void setup() {
    Serial.begin(SERIAL_BAUD);
    delay(500);

    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    printNodeInfo();

    // ---------- Find routerens BSSID og kanal (hvis de ikke er sat fast) ----------
    uint8_t channel = WIFI_CHANNEL;
    uint8_t bssid[MAC_LEN];
    memcpy(bssid, ROUTER_BSSID, MAC_LEN);

    const bool needScan = channel == 0 || (FILTER_BY_BSSID && macIsZero(bssid));
    if (needScan) {
        RouterInfo router;
        if (!findRouter(WIFI_SSID, router)) {
            halt("Kunne ikke finde WIFI_SSID. Sæt WIFI_CHANNEL og ROUTER_BSSID fast i config.h.");
        }
        if (channel == 0) channel = router.channel;
        if (macIsZero(bssid)) memcpy(bssid, router.bssid, MAC_LEN);
    }

    // ---------- Start sniffer ----------
    if (!snifferBegin(channel, FILTER_BY_BSSID ? bssid : nullptr, GATEWAY_MAC)) {
        halt("Sniffer kunne ikke starte.");
    }

    char bssidStr[18];
    macToString(bssid, bssidStr, sizeof(bssidStr));
    Serial.printf("Sniffer kører på kanal %u. BSSID-filter: %s. Whitelist: %s\n",
                  channel, FILTER_BY_BSSID ? bssidStr : "fra", USE_WHITELIST ? "til" : "fra");

    lastReportMs = millis();

    // TODO forsøg 3: start ESP-NOW mod GATEWAY_MAC
}

void loop() {
    SniffedFrame frame;
    while (snifferRead(frame, pdMS_TO_TICKS(10))) {
        if (frame.rssi < RSSI_MIN_DBM) continue;
        if (USE_WHITELIST && !isWhitelisted(frame.mac)) continue;
        addMeasurement(frame);
    }

    if (millis() - lastReportMs >= SNIFFER_REPORT_INTERVAL_MS) {
        lastReportMs = millis();
        printReport();
    }
}
