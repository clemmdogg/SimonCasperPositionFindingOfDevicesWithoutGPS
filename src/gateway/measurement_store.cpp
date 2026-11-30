#include "measurement_store.h"

#include <string.h>

namespace {

struct Sample {
    uint32_t timeMs;
    int8_t   rssi;
};

/// Ringbuffer med de seneste målinger fra ét anker.
struct AnchorSamples {
    Sample  samples[RSSI_SAMPLES_PER_ANCHOR];
    uint8_t next;   // Hvor næste måling skrives
    uint8_t count;  // Antal gyldige målinger (maks RSSI_SAMPLES_PER_ANCHOR)
};

struct Device {
    bool          used;
    bool          updated;     // Nye målinger siden sidste positionsberegning
    char          id[DEVICE_ID_LEN];
    uint32_t      lastSeenMs;
    AnchorSamples anchors[ANCHOR_COUNT];
};

Device   devices[POSITION_MAX_DEVICES];
uint16_t deviceCount = 0;

Device* find(const char* id) {
    for (Device& d : devices) {
        if (d.used && strcmp(d.id, id) == 0) return &d;
    }
    return nullptr;
}

/// Finder en ledig plads – eller genbruger den længst inaktive enhed.
Device& allocate(uint32_t nowMs) {
    Device* oldest = &devices[0];
    for (Device& d : devices) {
        if (!d.used) {
            deviceCount++;
            return d;
        }
        if (nowMs - d.lastSeenMs > nowMs - oldest->lastSeenMs) oldest = &d;
    }
    return *oldest;  // Tabellen er fuld – antallet er uændret
}

/// Median af målingerne i vinduet. Returnerer false hvis der ingen er.
bool windowMedian(const AnchorSamples& a, uint32_t nowMs, float& out) {
    int8_t values[RSSI_SAMPLES_PER_ANCHOR];
    uint8_t n = 0;
    for (uint8_t i = 0; i < a.count; i++) {
        if (nowMs - a.samples[i].timeMs <= RSSI_WINDOW_MS) values[n++] = a.samples[i].rssi;
    }
    if (n == 0) return false;

    // Insertion sort – få elementer, så det er hurtigt nok
    for (uint8_t i = 1; i < n; i++) {
        const int8_t v = values[i];
        int8_t j = i - 1;
        while (j >= 0 && values[j] > v) {
            values[j + 1] = values[j];
            j--;
        }
        values[j + 1] = v;
    }
    out = (n % 2) ? values[n / 2] : (values[n / 2 - 1] + values[n / 2]) / 2.0f;
    return true;
}

}  // namespace

void storeAdd(const char* id, uint8_t anchorIndex, int8_t rssi, uint32_t nowMs) {
    if (anchorIndex >= ANCHOR_COUNT) return;

    Device* d = find(id);
    if (d == nullptr) {
        d = &allocate(nowMs);
        memset(d, 0, sizeof(*d));
        d->used = true;
        memcpy(d->id, id, DEVICE_ID_LEN);
    }

    AnchorSamples& a = d->anchors[anchorIndex];
    a.samples[a.next] = {nowMs, rssi};
    a.next = (a.next + 1) % RSSI_SAMPLES_PER_ANCHOR;
    if (a.count < RSSI_SAMPLES_PER_ANCHOR) a.count++;

    d->lastSeenMs = nowMs;
    d->updated    = true;
}

void storeForEachUpdated(uint32_t nowMs, void (*fn)(const DeviceSnapshot&)) {
    for (Device& d : devices) {
        if (!d.used || !d.updated) continue;
        d.updated = false;

        DeviceSnapshot snap;
        memcpy(snap.id, d.id, DEVICE_ID_LEN);
        snap.anchorCount = 0;
        for (uint8_t i = 0; i < ANCHOR_COUNT; i++) {
            snap.hasAnchor[i] = windowMedian(d.anchors[i], nowMs, snap.medianRssi[i]);
            if (snap.hasAnchor[i]) snap.anchorCount++;
        }
        fn(snap);
    }
}

void storeExpire(uint32_t nowMs) {
    for (Device& d : devices) {
        if (d.used && nowMs - d.lastSeenMs > RSSI_WINDOW_MS) {
            memset(&d, 0, sizeof(d));
            deviceCount--;
        }
    }
}

uint16_t storeCount() {
    return deviceCount;
}
