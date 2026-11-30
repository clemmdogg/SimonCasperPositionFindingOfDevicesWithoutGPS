#include "id_registry.h"

#include <Arduino.h>
#include <esp_random.h>
#include <time.h>

#include "config.h"
#include "mac_utils.h"

namespace {

struct Entry {
    bool     used;
    uint8_t  mac[MAC_LEN];
    char     id[DEVICE_ID_LEN];
    uint32_t lastSeenMs;
};

Entry    table[ID_REGISTRY_MAX];
uint16_t count = 0;
int      lastDay = -1;  // Dag i året (UTC) ved sidste rotation, -1 = ukendt

/// Overskriver posten, så MAC'en ikke ligger tilbage i RAM.
void wipe(Entry& e) {
    memset(&e, 0, sizeof(e));
}

bool idInUse(const char* id) {
    for (const Entry& e : table) {
        if (e.used && strcmp(e.id, id) == 0) return true;
    }
    return false;
}

void generateId(char* out) {
    do {
        snprintf(out, DEVICE_ID_LEN, "%08lx", static_cast<unsigned long>(esp_random()));
    } while (idInUse(out));
}

/// Finder en ledig plads – eller frigør den længst inaktive post hvis tabellen er fuld.
Entry& freeSlot() {
    Entry* oldest = &table[0];
    for (Entry& e : table) {
        if (!e.used) return e;
        if (millis() - e.lastSeenMs > millis() - oldest->lastSeenMs) oldest = &e;
    }
    wipe(*oldest);
    count--;
    return *oldest;
}

void clearAll() {
    for (Entry& e : table) wipe(e);
    count = 0;
}

}  // namespace

void idRegistryLookup(const uint8_t* mac, char* idOut) {
    for (Entry& e : table) {
        if (e.used && macEquals(e.mac, mac)) {
            e.lastSeenMs = millis();
            memcpy(idOut, e.id, DEVICE_ID_LEN);
            return;
        }
    }

    // Id'et genereres FØR posten tages i brug - ellers finder idInUse() posten selv
    // og genererer i en uendelig løkke.
    char newId[DEVICE_ID_LEN];
    generateId(newId);

    Entry& e = freeSlot();
    e.used = true;
    memcpy(e.mac, mac, MAC_LEN);
    memcpy(e.id, newId, DEVICE_ID_LEN);
    e.lastSeenMs = millis();
    count++;
    memcpy(idOut, e.id, DEVICE_ID_LEN);

    if (DEBUG_LOG) {
        char macStr[18];
        macToString(mac, macStr, sizeof(macStr));
        Serial.printf("Id-registry: nyt id %s for %s (%u enheder)\n", e.id, macStr, count);
    }
}

void idRegistryMaintain() {
    // Udløb efter inaktivitet
    for (Entry& e : table) {
        if (e.used && millis() - e.lastSeenMs > ID_EXPIRY_MS) {
            wipe(e);
            count--;
        }
    }

    // Daglig rotation (kun når tiden er sat via NTP)
    if (!ID_ROTATE_DAILY) return;
    const time_t now = time(nullptr);
    if (now < 1577836800) return;  // Før 2020 = tiden er ikke sat
    struct tm utc;
    gmtime_r(&now, &utc);
    if (lastDay != -1 && utc.tm_yday != lastDay) {
        clearAll();
        Serial.println(F("Id-registry: ny dag - alle id'er nulstillet."));
    }
    lastDay = utc.tm_yday;
}

uint16_t idRegistryCount() {
    return count;
}
