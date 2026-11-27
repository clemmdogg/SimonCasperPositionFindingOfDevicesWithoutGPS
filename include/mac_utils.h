/**
 * mac_utils.h – Små hjælpefunktioner til MAC-adresser (6 bytes).
 */
#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>

constexpr size_t MAC_LEN = 6;

inline bool macEquals(const uint8_t* a, const uint8_t* b) {
    return memcmp(a, b, MAC_LEN) == 0;
}

inline bool macIsZero(const uint8_t* mac) {
    for (size_t i = 0; i < MAC_LEN; i++) {
        if (mac[i] != 0) return false;
    }
    return true;
}

/// Multicast/broadcast: laveste bit i første byte er sat. Kan aldrig være en afsender.
inline bool macIsMulticast(const uint8_t* mac) {
    return (mac[0] & 0x01) != 0;
}

/// "Locally administered" bit: sat når telefonen bruger en tilfældig (privat) MAC-adresse.
inline bool macIsRandomized(const uint8_t* mac) {
    return (mac[0] & 0x02) != 0;
}

/// Skriver MAC som "aa:bb:cc:dd:ee:ff". out skal have plads til mindst 18 tegn.
inline void macToString(const uint8_t* mac, char* out, size_t outLen) {
    snprintf(out, outLen, "%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}
