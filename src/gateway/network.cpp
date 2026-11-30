#include "network.h"

#include <Arduino.h>
#include <WiFi.h>
#include <time.h>

#include "config.h"

namespace {
// Tider før 2020 betyder at uret ikke er sat (ESP32 starter i 1970).
constexpr time_t VALID_TIME_AFTER = 1577836800;  // 2020-01-01
}

bool wifiConnect() {
    Serial.printf("Forbinder til WiFi \"%s\" ...\n", WIFI_SSID);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    const uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - start > WIFI_CONNECT_TIMEOUT_MS) {
            Serial.printf("WiFi: timeout (status %d). Tjek SSID/password og at netværket er 2,4 GHz.\n",
                          static_cast<int>(WiFi.status()));
            return false;
        }
        delay(250);
    }

    Serial.printf("WiFi: forbundet. IP %s, kanal %d, RSSI %d dBm\n",
                  WiFi.localIP().toString().c_str(), static_cast<int>(WiFi.channel()),
                  static_cast<int>(WiFi.RSSI()));

    // Ankre, ESP-NOW og gateway skal være på samme kanal
    if (WIFI_CHANNEL != 0 && WiFi.channel() != WIFI_CHANNEL) {
        Serial.printf("ADVARSEL: routeren kører på kanal %d, men WIFI_CHANNEL i config.h er %d.\n",
                      static_cast<int>(WiFi.channel()), WIFI_CHANNEL);
    }
    return true;
}

bool timeSync() {
    Serial.printf("Henter tid fra %s ...\n", NTP_SERVER);
    configTime(0, 0, NTP_SERVER);  // UTC, ingen sommertid

    const uint32_t start = millis();
    while (!timeIsValid()) {
        if (millis() - start > NTP_TIMEOUT_MS) {
            Serial.println(F("NTP: intet svar. Har netværket internet? Ellers sæt NTP_SERVER til en lokal server."));
            return false;
        }
        delay(200);
    }

    char ts[25];
    isoTimestamp(ts, sizeof(ts));
    Serial.printf("NTP: tid sat til %s\n", ts);
    return true;
}

bool timeIsValid() {
    return time(nullptr) > VALID_TIME_AFTER;
}

bool isoTimestamp(char* out, size_t outLen) {
    if (!timeIsValid()) {
        if (outLen > 0) out[0] = '\0';
        return false;
    }
    const time_t now = time(nullptr);
    struct tm utc;
    gmtime_r(&now, &utc);
    strftime(out, outLen, "%Y-%m-%dT%H:%M:%SZ", &utc);
    return true;
}
