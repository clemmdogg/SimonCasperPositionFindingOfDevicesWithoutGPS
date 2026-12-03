#include "positioning.h"

#include <math.h>

namespace {

constexpr float MIN_DISTANCE_M = 0.1f;  // Undgår division med 0 i vægtene

float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

float weightFor(float distance) {
    const float d = distance < MIN_DISTANCE_M ? MIN_DISTANCE_M : distance;
    return 1.0f / (d * d);  // Tætte ankre har mest at sige – deres RSSI er mest pålidelig
}

/**
 * Vægtet centroide: x = Σ(wᵢ·xᵢ) / Σwᵢ, y = Σ(wᵢ·yᵢ) / Σwᵢ, med wᵢ = 1/dᵢ².
 */
bool weightedCentroid(const AnchorDistance* a, uint8_t n, float& x, float& y) {
    float sumW = 0, sumX = 0, sumY = 0;
    for (uint8_t i = 0; i < n; i++) {
        const float w = weightFor(a[i].distance);
        sumW += w;
        sumX += w * a[i].x;
        sumY += w * a[i].y;
    }
    if (sumW <= 0) return false;
    x = sumX / sumW;
    y = sumY / sumW;
    return true;
}

/**
 * Trilateration med (vægtet) mindste kvadraters metode.
 *
 * Hvert anker giver en cirkelligning: (x - xᵢ)² + (y - yᵢ)² = dᵢ²
 * Trækkes referenceankerets (r) ligning fra, forsvinder x² og y², og vi får en
 * lineær ligning pr. øvrigt anker:
 *
 *   2(xᵢ - xᵣ)·x + 2(yᵢ - yᵣ)·y = (xᵢ² - xᵣ²) + (yᵢ² - yᵣ²) + dᵣ² - dᵢ²
 *
 * Det giver systemet A·p = b (n-1 ligninger, 2 ubekendte), som løses med
 * normalligningerne (AᵀWA)·p = AᵀWb. Med 4 ankre er systemet overbestemt,
 * og målefejlene udjævnes.
 *
 * Referencen er ankeret med kortest afstand (den mest pålidelige måling).
 */
bool leastSquares(const AnchorDistance* a, uint8_t n, float& x, float& y) {
    uint8_t r = 0;
    for (uint8_t i = 1; i < n; i++) {
        if (a[i].distance < a[r].distance) r = i;
    }
    const AnchorDistance& ref = a[r];

    // Elementer i AᵀWA (2x2, symmetrisk) og AᵀWb (2x1)
    float s11 = 0, s12 = 0, s22 = 0, t1 = 0, t2 = 0;
    for (uint8_t i = 0; i < n; i++) {
        if (i == r) continue;
        const float ai1 = 2.0f * (a[i].x - ref.x);
        const float ai2 = 2.0f * (a[i].y - ref.y);
        const float bi  = (a[i].x * a[i].x - ref.x * ref.x) + (a[i].y * a[i].y - ref.y * ref.y) +
                          ref.distance * ref.distance - a[i].distance * a[i].distance;
        const float w = weightFor(a[i].distance);

        s11 += w * ai1 * ai1;
        s12 += w * ai1 * ai2;
        s22 += w * ai2 * ai2;
        t1  += w * ai1 * bi;
        t2  += w * ai2 * bi;
    }

    // Løs 2x2-systemet med Cramers regel
    const float det = s11 * s22 - s12 * s12;
    if (fabsf(det) < 1e-6f) return false;  // Ankrene ligger på linje – ingen entydig løsning
    x = (t1 * s22 - t2 * s12) / det;
    y = (s11 * t2 - s12 * t1) / det;
    return isfinite(x) && isfinite(y);
}

/// RMS af forskellen mellem målt afstand og afstanden fra (x, y) til hvert anker.
float rmsError(const AnchorDistance* a, uint8_t n, float x, float y) {
    float sum = 0;
    for (uint8_t i = 0; i < n; i++) {
        const float actual = hypotf(x - a[i].x, y - a[i].y);
        const float diff = actual - a[i].distance;
        sum += diff * diff;
    }
    return sqrtf(sum / n);
}

}  // namespace

bool estimatePosition(const AnchorDistance* anchors, uint8_t count,
                      PositionMethod method, PositionResult& out) {
    if (count < 3) return false;

    float x = 0, y = 0;
    bool ok = false;
    switch (method) {
        case PositionMethod::WeightedCentroid:
            ok = weightedCentroid(anchors, count, x, y);
            break;
        case PositionMethod::LeastSquares:
            ok = leastSquares(anchors, count, x, y);
            if (!ok) ok = weightedCentroid(anchors, count, x, y);  // Reserve
            break;
    }
    if (!ok) return false;

    out.rawX = x;
    out.rawY = y;

    // Afstand fra den ubeskårne position til områdets kant (0 hvis indenfor).
    // Bruges af gatewayen til at afvise enheder uden for området.
    const float dx = fmaxf(fmaxf(-x, x - AREA_WIDTH_M), 0.0f);
    const float dy = fmaxf(fmaxf(-y, y - AREA_HEIGHT_M), 0.0f);
    out.outsideM = hypotf(dx, dy);

    // Den udsendte position beskæres til området
    out.x      = clampf(x, 0.0f, AREA_WIDTH_M);
    out.y      = clampf(y, 0.0f, AREA_HEIGHT_M);
    out.errorM = rmsError(anchors, count, out.x, out.y);
    return true;
}
