/**
 * measurement_store.h – Gemmer de seneste RSSI-målinger pr. enhed og pr. anker.
 *
 * Enheder identificeres med deres tilfældige id (fra id_registry), ikke MAC.
 * Målinger ældre end RSSI_WINDOW_MS bruges ikke, og enheder der ikke er
 * set i et stykke tid slettes.
 */
#pragma once

#include <stdint.h>

#include "config.h"
#include "id_registry.h"

/// Filtrerede målinger for én enhed – klar til positionsberegning.
struct DeviceSnapshot {
    char    id[DEVICE_ID_LEN];
    bool    hasAnchor[ANCHOR_COUNT];   // true hvis ankeret har målinger i vinduet
    float   medianRssi[ANCHOR_COUNT];  // Median af RSSI i vinduet (dBm)
    uint8_t anchorCount;               // Antal ankre med målinger
};

/// Tilføjer én måling. anchorIndex er indeks i ANCHORS (0..ANCHOR_COUNT-1).
void storeAdd(const char* id, uint8_t anchorIndex, int8_t rssi, uint32_t nowMs);

/// Kalder fn for hver enhed der har fået nye målinger siden sidste kald.
void storeForEachUpdated(uint32_t nowMs, void (*fn)(const DeviceSnapshot&));

/// Sletter enheder uden målinger i vinduet.
void storeExpire(uint32_t nowMs);

/// Antal enheder der følges lige nu.
uint16_t storeCount();
