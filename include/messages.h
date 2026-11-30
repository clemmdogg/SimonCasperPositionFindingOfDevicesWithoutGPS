/**
 * messages.h – Beskedformat mellem anker og gateway (sendes over ESP-NOW).
 *
 * Et anker samler sine målinger i et interval (ANCHOR_SEND_INTERVAL_MS) og sender
 * én besked med op til MSG_MAX_ENTRIES enheder. Er der flere, sendes flere beskeder.
 *
 * Ændres formatet, skal MSG_VERSION tælles op, og ALLE enheder skal have ny firmware.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "mac_utils.h"

constexpr uint8_t MSG_VERSION     = 1;
constexpr uint8_t MSG_MAX_ENTRIES = 30;      // 5 + 30 * 8 = 245 bytes (ESP-NOW maks 250)
constexpr size_t  ESPNOW_MAX_PAYLOAD = 250;

/// Én enhed set af ankeret i intervallet.
struct __attribute__((packed)) MeasurementEntry {
    uint8_t mac[MAC_LEN];  // Enhedens MAC (sendes kun krypteret, gemmes aldrig)
    int8_t  rssi;          // Gennemsnitlig RSSI i intervallet (dBm)
    uint8_t packets;       // Antal pakker gennemsnittet bygger på (maks 255)
};

struct __attribute__((packed)) MeasurementMsg {
    uint8_t  version;   // = MSG_VERSION
    uint8_t  anchorId;  // Afsenderens NODE_ID
    uint16_t seq;       // Løbenummer – gatewayen kan se om beskeder er tabt
    uint8_t  count;     // Antal gyldige entries
    MeasurementEntry entries[MSG_MAX_ENTRIES];
};

static_assert(sizeof(MeasurementMsg) <= ESPNOW_MAX_PAYLOAD, "MeasurementMsg er for stor til ESP-NOW");

/// Antal bytes der skal sendes for en besked med 'count' entries.
constexpr size_t measurementMsgSize(uint8_t count) {
    return offsetof(MeasurementMsg, entries) + count * sizeof(MeasurementEntry);
}
