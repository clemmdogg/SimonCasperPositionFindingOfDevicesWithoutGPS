/**
 * Anker – placeres i et hjørne af området.
 *
 *   1. Sniffer WiFi-pakker i promiscuous mode og samler RSSI pr. enhed.
 *   2. Hvert ANCHOR_SEND_INTERVAL_MS sendes gennemsnitlig RSSI pr. enhed
 *      til gatewayen over krypteret ESP-NOW (se messages.h).
 *
 * Med DEBUG_LOG skrives en oversigt til Serial hvert interval:
 *   MAC  R  pakker  gns. RSSI  min  max
 *   R = "*" hvis MAC'en er tilfældig/privat (locally administered bit).
 */
#include <Arduino.h>
#include <WiFi.h>

#include "anchors.h"
#include "config.h"
#include "espnow_link.h"
#include "mac_utils.h"
#include "messages.h"
#include "node_info.h"
#include "router_discovery.h"
#include "sniffer.h"

namespace {

// ---------- Statistik pr. enhed i det aktuelle interval ----------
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
uint32_t    lastSendMs = 0;
uint16_t    sequence = 0;
uint32_t    sendFailures = 0;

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

int8_t averageRssi(const DeviceStats& d) {
    return static_cast<int8_t>(lroundf(static_cast<float>(d.rssiSum) / d.packets));
}

/// Sender intervallets målinger til gatewayen – flere beskeder hvis der er mange enheder.
void sendMeasurements() {
    MeasurementMsg msg;
    msg.version  = MSG_VERSION;
    msg.anchorId = NODE_ID;

    uint8_t next = 0;
    do {  // Sender også en tom besked, så gatewayen kan se at ankeret lever
        msg.seq   = sequence++;
        msg.count = 0;
        while (next < deviceCount && msg.count < MSG_MAX_ENTRIES) {
            const DeviceStats& d = devices[next++];
            MeasurementEntry& e = msg.entries[msg.count++];
            memcpy(e.mac, d.mac, MAC_LEN);
            e.rssi    = averageRssi(d);
            e.packets = d.packets > 255 ? 255 : d.packets;
        }
        if (!espnowSend(GATEWAY_MAC, &msg, measurementMsgSize(msg.count))) {
            sendFailures++;
        }
    } while (next < deviceCount);
}

void printReport() {
    const SnifferStats s = snifferGetStats();
    Serial.printf("\n--- %lu ms | enheder: %u | pakker: %lu, accepteret: %lu, tabt i kø: %lu | ESP-NOW seq %u, fejl %lu ---\n",
                  millis(), deviceCount, s.received, s.accepted, s.dropped, sequence, sendFailures);

    for (uint8_t i = 0; i < deviceCount; i++) {
        const DeviceStats& d = devices[i];
        char macStr[18];
        macToString(d.mac, macStr, sizeof(macStr));
        Serial.printf("  %s %s  %4u pk  gns %4d dBm  min %4d  max %4d\n",
                      macStr, macIsRandomized(d.mac) ? "*" : " ", d.packets,
                      averageRssi(d), d.rssiMin, d.rssiMax);
    }
    if (devicesOverflow > 0) {
        Serial.printf("  (%lu pakker fra flere enheder end SNIFFER_MAX_DEVICES)\n", devicesOverflow);
    }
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

    if (macIsZero(GATEWAY_MAC)) {
        halt("GATEWAY_MAC er ikke sat i config.h. Start gatewayen og aflæs dens 'MAC (STA)'.");
    }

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

    // ---------- Start sniffer (sætter også kanalen) ----------
    if (!snifferBegin(channel, FILTER_BY_BSSID ? bssid : nullptr, GATEWAY_MAC)) {
        halt("Sniffer kunne ikke starte.");
    }

    char bssidStr[18];
    macToString(bssid, bssidStr, sizeof(bssidStr));
    Serial.printf("Sniffer kører på kanal %u. BSSID-filter: %s. Whitelist: %s\n",
                  channel, FILTER_BY_BSSID ? bssidStr : "fra", USE_WHITELIST ? "til" : "fra");

    // ---------- ESP-NOW til gatewayen (samme kanal som snifferen) ----------
    if (!espnowBegin(false) || !espnowAddPeer(GATEWAY_MAC)) {
        halt("ESP-NOW kunne ikke starte.");
    }

    lastSendMs = millis();
}

void loop() {
    SniffedFrame frame;
    while (snifferRead(frame, pdMS_TO_TICKS(10))) {
        if (frame.rssi < RSSI_MIN_DBM) continue;
        if (isOwnNode(frame.mac)) continue;  // Vores egne ankre/gateway er ikke "enheder"
        if (USE_WHITELIST && !isWhitelisted(frame.mac)) continue;
        addMeasurement(frame);
    }

    if (millis() - lastSendMs >= ANCHOR_SEND_INTERVAL_MS) {
        lastSendMs = millis();
        sendMeasurements();
        if (DEBUG_LOG) printReport();

        deviceCount = 0;
        devicesOverflow = 0;
    }
}
