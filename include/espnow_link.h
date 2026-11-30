/**
 * espnow_link.h – Krypteret kommunikation mellem ankre og gateway med ESP-NOW.
 *
 * Kryptering (ESPNOW_USE_ENCRYPTION i config.h):
 *   - PMK (ESPNOW_PMK) er fælles for alle enheder og krypterer LMK.
 *   - LMK (ESPNOW_LMK) krypterer selve beskederne mellem to peers.
 *   - Begge sider skal have hinanden som krypteret peer – derfor skal gatewayen
 *     kende ankrenes MAC-adresser (ANCHORS i config.h).
 *
 * ESP-NOW sender altid på den kanal WiFi-radioen står på lige nu
 * (routerens kanal på gatewayen, sniffer-kanalen på ankrene).
 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <freertos/FreeRTOS.h>

#include "mac_utils.h"
#include "messages.h"

struct EspNowPacket {
    uint8_t sender[MAC_LEN];
    uint8_t data[ESPNOW_MAX_PAYLOAD];
    size_t  len;
};

/// Starter ESP-NOW. WiFi skal være startet (STA-mode) først.
/// @param enableReceive true på gatewayen – modtagne pakker lægges i en kø.
bool espnowBegin(bool enableReceive);

/// Tilføjer en peer (krypteret hvis ESPNOW_USE_ENCRYPTION).
bool espnowAddPeer(const uint8_t* mac);

/// Sender data til en peer. Returnerer false hvis pakken ikke kunne lægges i sendekøen.
bool espnowSend(const uint8_t* mac, const void* data, size_t len);

/// Henter næste modtagne pakke. Returnerer false hvis køen er tom efter waitTicks.
bool espnowReceive(EspNowPacket& out, TickType_t waitTicks = 0);

/// Antal modtagne pakker der blev smidt væk fordi køen var fuld.
uint32_t espnowDroppedCount();
