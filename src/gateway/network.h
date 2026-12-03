/**
 * network.h – Gatewayens WiFi-forbindelse og tid (NTP).
 */
#pragma once

#include <stddef.h>

/// Forbinder til WIFI_SSID. Returnerer false ved timeout (WIFI_CONNECT_TIMEOUT_MS).
bool wifiConnect();

/// Starter mDNS og slår serveren (MQTT_HOST, f.eks. "simoncasper-pi.local") op.
/// Skriver den fundne IP til Serial. Returnerer false hvis navnet ikke kunne findes.
bool serverLookup();

/// Henter tid fra NTP_SERVER (UTC). Returnerer false hvis der ikke kom svar inden NTP_TIMEOUT_MS.
bool timeSync();

/// true når uret er sat via NTP.
bool timeIsValid();

/// Skriver aktuel UTC-tid som ISO 8601, f.eks. "2026-11-30T10:15:03Z".
/// Er tiden ikke synkroniseret, skrives en tom streng og false returneres.
bool isoTimestamp(char* out, size_t outLen);
