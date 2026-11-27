/**
 * sniffer.h – Opfanger WiFi-pakker i promiscuous mode og udleverer (afsender-MAC, RSSI).
 *
 * Kun pakker SENDT AF en klient (telefon) bruges, så RSSI er telefonens signal
 * og ikke routerens. Med BSSID-filter tages kun klienter på det valgte netværk med.
 *
 * Callback'en fra WiFi-driveren kører i WiFi-tasken og skal være hurtig,
 * så pakkerne lægges i en kø og hentes med snifferRead() fra loop().
 */
#pragma once

#include <stdint.h>
#include <freertos/FreeRTOS.h>

#include "mac_utils.h"

struct SniffedFrame {
    uint8_t  mac[MAC_LEN];  // Afsenderens (telefonens) MAC
    int8_t   rssi;          // Signalstyrke i dBm
    uint32_t timestampMs;   // millis() da pakken blev modtaget
    uint8_t  frameType;     // 0 = management, 2 = data
};

struct SnifferStats {
    uint32_t received;  // Alle pakker driveren har givet os
    uint32_t accepted;  // Pakker der kom gennem filtrene
    uint32_t dropped;   // Accepterede pakker der ikke var plads til i køen
};

/**
 * Starter sniffing på en fast kanal.
 * @param channel     WiFi-kanal (1-13)
 * @param bssidFilter Kun pakker til/fra dette netværk tages med. nullptr = ingen filter.
 * @param ignoreMac   En MAC der altid ignoreres (f.eks. gatewayen). nullptr = ingen.
 */
bool snifferBegin(uint8_t channel, const uint8_t* bssidFilter, const uint8_t* ignoreMac);

/// Henter næste pakke fra køen. Returnerer false hvis køen er tom efter waitTicks.
bool snifferRead(SniffedFrame& out, TickType_t waitTicks = 0);

SnifferStats snifferGetStats();
