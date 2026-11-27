#include "router_discovery.h"

#include <Arduino.h>
#include <WiFi.h>

bool findRouter(const char* ssid, RouterInfo& out) {
    Serial.printf("Scanner efter \"%s\" ...\n", ssid);
    const int count = WiFi.scanNetworks(false, true);  // blokerende, inkl. skjulte netværk

    bool found = false;
    for (int i = 0; i < count; i++) {
        if (WiFi.SSID(i) != ssid) continue;

        char bssidStr[18];
        macToString(WiFi.BSSID(i), bssidStr, sizeof(bssidStr));
        Serial.printf("  Fundet: BSSID %s  kanal %2d  RSSI %4d dBm\n",
                      bssidStr, static_cast<int>(WiFi.channel(i)), static_cast<int>(WiFi.RSSI(i)));

        if (!found || WiFi.RSSI(i) > out.rssi) {
            memcpy(out.bssid, WiFi.BSSID(i), MAC_LEN);
            out.channel = WiFi.channel(i);
            out.rssi    = WiFi.RSSI(i);
            found = true;
        }
    }

    WiFi.scanDelete();
    if (!found) Serial.println(F("  Ingen access points med det SSID fundet."));
    return found;
}
