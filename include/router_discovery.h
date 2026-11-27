/**
 * router_discovery.h – Finder routerens BSSID og kanal ved at scanne efter WIFI_SSID.
 *
 * Bruges når ROUTER_BSSID og/eller WIFI_CHANNEL i config.h er sat til 0 (= automatisk),
 * så ankrene ikke skal have routerens MAC og kanal skrevet ind i hånden.
 */
#pragma once

#include <stdint.h>

#include "mac_utils.h"

struct RouterInfo {
    uint8_t bssid[MAC_LEN];
    uint8_t channel;
    int32_t rssi;
};

/**
 * Scanner efter access points med det givne SSID og skriver dem til Serial.
 * Hvis der er flere (f.eks. skolenet med mange AP'er), vælges det stærkeste.
 * WiFi skal være i STA-mode og ikke forbundet.
 * @return true hvis mindst ét AP med SSID'et blev fundet.
 */
bool findRouter(const char* ssid, RouterInfo& out);
