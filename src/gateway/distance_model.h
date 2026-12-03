/**
 * distance_model.h – Omregning fra signalstyrke (RSSI) til afstand.
 *
 * Log-distance path loss-modellen:
 *
 *     d = 10 ^ ((A - RSSI) / (10 * n))
 *
 *   A = RSSI målt i 1 meters afstand
 *   n = hvor hurtigt signalet aftager (ca. 2 i frit rum, 3-4 indendørs med forhindringer)
 *
 * A og n er kalibreret pr. anker (rssiAt1m og pathLossExp i ANCHORS i config.h),
 * fordi antenner og placering ikke er ens. Skal en anden afstandsmetode bruges
 * (f.eks. Wi-Fi FTM på ESP32-S2/S3/C3), er det kun denne fil der skal udskiftes.
 */
#pragma once

#include <math.h>

#include "config.h"

inline float rssiToDistance(float rssi, const AnchorConfig& anchor) {
    const float d = powf(10.0f, (anchor.rssiAt1m - rssi) / (10.0f * anchor.pathLossExp));
    return d > DISTANCE_MAX_M ? DISTANCE_MAX_M : d;
}
