/**
 * positioning.h – Beregner (x, y) ud fra afstande til ankre med kendt placering.
 *
 * Ren matematik uden afhængighed af ESP32 – kan genbruges og testes for sig.
 * Metoden vælges med POSITION_METHOD i config.h.
 */
#pragma once

#include <stdint.h>

#include "config.h"

struct AnchorDistance {
    float x;         // Ankerets placering (m)
    float y;
    float distance;  // Estimeret afstand fra anker til enhed (m)
};

struct PositionResult {
    float x;         // Estimeret position (m), beskåret til området
    float y;
    float rawX;      // Position før beskæring – kan ligge uden for området
    float rawY;
    float outsideM;  // Hvor langt (rawX, rawY) ligger uden for området (0 = indenfor)
    float errorM;    // RMS-afvigelse mellem målte afstande og afstande fra (x, y) til ankrene
};

/// Beregner position med den valgte metode. Kræver mindst 3 ankre.
/// Returnerer false hvis positionen ikke kan bestemmes (f.eks. for få ankre).
bool estimatePosition(const AnchorDistance* anchors, uint8_t count,
                      PositionMethod method, PositionResult& out);
