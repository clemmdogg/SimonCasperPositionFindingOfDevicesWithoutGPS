/**
 * anchors.h – Opslag i ankerlisten (ANCHORS i config.h).
 */
#pragma once

#include "config.h"
#include "mac_utils.h"

/// Finder ankeret med den givne MAC. Returnerer nullptr hvis MAC'en ikke er et anker.
inline const AnchorConfig* findAnchorByMac(const uint8_t* mac) {
    for (uint8_t i = 0; i < ANCHOR_COUNT; i++) {
        if (!macIsZero(ANCHORS[i].mac) && macEquals(ANCHORS[i].mac, mac)) return &ANCHORS[i];
    }
    return nullptr;
}

/// true hvis MAC'en tilhører et af vores egne ankre eller gatewayen.
inline bool isOwnNode(const uint8_t* mac) {
    return findAnchorByMac(mac) != nullptr || macEquals(mac, GATEWAY_MAC);
}
