/**
 * distance_model.h – Omregning fra signalstyrke (RSSI) til afstand.
 *
 * Log-distance path loss-modellen:
 *
 *     d = 10 ^ ((A - RSSI) / (10 * n))
 *
 *   A = RSSI_AT_1M         (RSSI målt i 1 meters afstand)
 *   n = PATH_LOSS_EXPONENT (ca. 2 i frit rum, 3-4 indendørs med forhindringer)
 *
 * Begge kalibreres i forsøg 2. Skal en anden afstandsmetode bruges (f.eks. Wi-Fi FTM
 * på ESP32-S2/S3/C3), er det kun denne fil der skal udskiftes.
 */
#pragma once

#include <math.h>

#include "config.h"

inline float rssiToDistance(float rssi) {
    const float d = powf(10.0f, (RSSI_AT_1M - rssi) / (10.0f * PATH_LOSS_EXPONENT));
    return d > DISTANCE_MAX_M ? DISTANCE_MAX_M : d;
}
