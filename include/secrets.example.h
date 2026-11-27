/**
 * secrets.example.h – Skabelon for hemmelige indstillinger.
 *
 * Kopier denne fil til include/secrets.h og udfyld værdierne.
 * secrets.h er i .gitignore og må ALDRIG committes.
 */
#pragma once

#include <stdint.h>

// ---------- WiFi (kun gatewayen forbinder til routeren) ----------
#define WIFI_SSID     "dit-netvaerk"
#define WIFI_PASSWORD "dit-password"

// ---------- MQTT-broker (lokal server) ----------
#define MQTT_HOST     "192.168.1.100"
#define MQTT_PORT     1883
#define MQTT_USER     "brugernavn"
#define MQTT_PASSWORD "password"

// ---------- ESP-NOW-kryptering ----------
// Præcis 16 tegn hver. Skal være ens på ALLE enheder.
#define ESPNOW_PMK "pmk-16-tegn-xxxx"   // Primary Master Key
#define ESPNOW_LMK "lmk-16-tegn-xxxx"   // Local Master Key

// ---------- Whitelist (bruges når USE_WHITELIST = true i config.h) ----------
// MAC-adresser på gruppens egne testtelefoner.
// NB: Brug telefonens MAC for netop dette WiFi (ved "privat/tilfældig adresse" er den netværksspecifik).
constexpr uint8_t WHITELIST_COUNT = 1;
constexpr uint8_t WHITELIST_MACS[WHITELIST_COUNT][6] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
};
