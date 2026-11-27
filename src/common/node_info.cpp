#include <Arduino.h>
#include <WiFi.h>

#include "config.h"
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
    Serial.printf("MAC (STA):   %s\n", WiFi.macAddress().c_str());
    if (WIFI_CHANNEL == 0) {
        Serial.println(F("WiFi-kanal:  automatisk (fra scanning)"));
    } else {
        Serial.printf("WiFi-kanal:  %d (fast, fra config.h)\n", WIFI_CHANNEL);
    }
    Serial.println(F("========================================"));
}
