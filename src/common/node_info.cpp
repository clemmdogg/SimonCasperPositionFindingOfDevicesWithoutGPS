#include <Arduino.h>
#include <WiFi.h>
#include <esp_mac.h>

#include "config.h"
#include "mac_utils.h"
#include "node_info.h"

void printNodeInfo() {
#if defined(ROLE_GATEWAY)
    const char* role = "gateway";
#elif defined(ROLE_ANCHOR)
    const char* role = "anchor";
#else
    const char* role = "ukendt";
#endif

    Serial.println();
    Serial.println(F("========================================"));
    Serial.printf("Rolle:       %s\n", role);
    Serial.printf("NODE_ID:     %d\n", NODE_ID);
    // Læses direkte fra chippen (eFuse). WiFi.macAddress() giver 00:00:... i core 3,
    // hvis WiFi-driveren ikke er færdigstartet endnu.
    uint8_t mac[MAC_LEN];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char macStr[18];
    macToString(mac, macStr, sizeof(macStr));
    Serial.printf("MAC (STA):   %s\n", macStr);
    Serial.printf("  config.h:  {0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X}\n",
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    if (WIFI_CHANNEL == 0) {
        Serial.println(F("WiFi-kanal:  automatisk (fra scanning)"));
    } else {
        Serial.printf("WiFi-kanal:  %d (fast, fra config.h)\n", WIFI_CHANNEL);
    }
    Serial.println(F("========================================"));
}
