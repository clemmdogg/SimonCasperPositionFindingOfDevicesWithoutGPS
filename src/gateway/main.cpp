/**
 * Gateway – samler målinger fra ankrene og sender dem til MQTT.
 *
 * Implementeret:
 *   - WiFi-forbindelse, NTP-tid og MQTT (TLS eller ukrypteret).
 *   - Modtager målinger fra ankrene over krypteret ESP-NOW (kun fra kendte ankre).
 *   - Oversætter MAC til tilfældigt id (id_registry) – rå MAC sendes aldrig videre.
 *   - Sender hver anker-besked til MQTT_TOPIC_RAW (når MQTT_PUBLISH_RAW er true).
 *   - Gemmer målinger (measurement_store), filtrerer med median, omregner til afstand
 *     (distance_model) og beregner (x, y) (positioning).
 *   - Sender {id, ts, x, y, anchors, err} til MQTT_TOPIC_POSITION hvert POSITION_INTERVAL_MS.
 *   - Status til MQTT_TOPIC_STATUS hvert MQTT_STATUS_INTERVAL_MS.
 */
#include <Arduino.h>
#include <WiFi.h>

#include "anchors.h"
#include "config.h"
#include "distance_model.h"
#include "espnow_link.h"
#include "id_registry.h"
#include "measurement_store.h"
#include "messages.h"
#include "mqtt_publisher.h"
#include "network.h"
#include "node_info.h"
#include "positioning.h"

namespace {

constexpr uint32_t MAINTAIN_INTERVAL_MS = 1000;

uint32_t lastStatusMs   = 0;
bool     firstStatus    = true;
uint32_t lastMaintainMs = 0;
uint32_t lastPositionMs = 0;
uint32_t positionsSent  = 0;
bool     warnedNoTime   = false;

// Afviste positioner pr. regel (se "Filter" i config.h)
uint32_t rejectedOutside = 0;
uint32_t rejectedError   = 0;
uint32_t rejectedWeak    = 0;

// Pr. anker: hvornår sidst hørt, sidste løbenummer og antal tabte beskeder
struct AnchorState {
    bool     seen;
    uint32_t lastSeenMs;
    uint16_t lastSeq;
    uint32_t lost;
};
AnchorState anchorState[ANCHOR_COUNT] = {};

uint32_t rejectedMessages = 0;  // Ukendt afsender eller ugyldigt format

// ---------- ESP-NOW-opsætning ----------
void addAnchorPeers() {
    for (uint8_t i = 0; i < ANCHOR_COUNT; i++) {
        if (macIsZero(ANCHORS[i].mac)) {
            Serial.printf("ADVARSEL: MAC for anker %u er ikke sat i config.h - dets beskeder afvises.\n",
                          ANCHORS[i].id);
            continue;
        }
        espnowAddPeer(ANCHORS[i].mac);
    }
}

// ---------- Validering af modtagne beskeder ----------
const MeasurementMsg* validate(const EspNowPacket& pkt, const AnchorConfig*& anchor) {
    anchor = findAnchorByMac(pkt.sender);
    if (anchor == nullptr) return nullptr;  // Ikke et af vores ankre

    if (pkt.len < measurementMsgSize(0)) return nullptr;
    const auto* msg = reinterpret_cast<const MeasurementMsg*>(pkt.data);
    if (msg->version != MSG_VERSION) return nullptr;
    if (msg->anchorId != anchor->id) return nullptr;  // Id passer ikke med afsenderens MAC
    if (msg->count > MSG_MAX_ENTRIES || pkt.len != measurementMsgSize(msg->count)) return nullptr;
    return msg;
}

void trackAnchor(const AnchorConfig& anchor, uint16_t seq) {
    AnchorState& s = anchorState[&anchor - ANCHORS];
    if (s.seen) {
        const uint16_t expected = s.lastSeq + 1;
        if (seq != expected) s.lost += static_cast<uint16_t>(seq - expected);
    }
    s.seen       = true;
    s.lastSeenMs = millis();
    s.lastSeq    = seq;
}

// ---------- MQTT: rå målinger ----------
// {"ts":"...","anchor":1,"seq":12,"devices":[{"id":"7c1e09ab","rssi":-61,"pk":4}, ...]}
void publishRaw(const MeasurementMsg& msg, const char (*ids)[DEVICE_ID_LEN]) {
    char ts[25];
    isoTimestamp(ts, sizeof(ts));

    static char payload[MQTT_BUFFER_SIZE];
    size_t len = snprintf(payload, sizeof(payload),
                          "{\"ts\":\"%s\",\"anchor\":%u,\"seq\":%u,\"devices\":[",
                          ts, msg.anchorId, msg.seq);

    for (uint8_t i = 0; i < msg.count && len < sizeof(payload); i++) {
        const MeasurementEntry& e = msg.entries[i];
        len += snprintf(payload + len, sizeof(payload) - len,
                        "%s{\"id\":\"%s\",\"rssi\":%d,\"pk\":%u}",
                        i == 0 ? "" : ",", ids[i], e.rssi, e.packets);
    }
    if (len < sizeof(payload)) {
        len += snprintf(payload + len, sizeof(payload) - len, "]}");
    }
    if (len >= sizeof(payload)) {
        Serial.println(F("MQTT: raw-besked for stor - øg MQTT_BUFFER_SIZE."));
        return;
    }
    mqttPublish(MQTT_TOPIC_RAW, payload);
}

void handleEspNow() {
    EspNowPacket pkt;
    while (espnowReceive(pkt)) {
        const AnchorConfig* anchor = nullptr;
        const MeasurementMsg* msg = validate(pkt, anchor);
        if (msg == nullptr) {
            rejectedMessages++;
            if (DEBUG_LOG) {
                char macStr[18];
                macToString(pkt.sender, macStr, sizeof(macStr));
                Serial.printf("ESP-NOW: afviste besked fra %s (%u bytes)\n", macStr, pkt.len);
            }
            continue;
        }

        trackAnchor(*anchor, msg->seq);
        if (DEBUG_LOG) {
            Serial.printf("ESP-NOW: anker %u seq %u - %u enheder\n", msg->anchorId, msg->seq, msg->count);
        }

        // MAC -> id én gang pr. enhed. Herfra bruges kun id'et.
        char ids[MSG_MAX_ENTRIES][DEVICE_ID_LEN];
        const uint8_t anchorIndex = anchor - ANCHORS;
        for (uint8_t i = 0; i < msg->count; i++) {
            idRegistryLookup(msg->entries[i].mac, ids[i]);
            storeAdd(ids[i], anchorIndex, msg->entries[i].rssi, millis());
        }

        if (MQTT_PUBLISH_RAW) publishRaw(*msg, ids);
    }
}

// ---------- Filter for usikre positioner ----------
/// Returnerer årsagen hvis positionen skal afvises, ellers nullptr. Tæller afvisningerne.
const char* filterReason(const DeviceSnapshot& snap, const PositionResult& pos) {
    if (!POSITION_FILTER_ENABLED) return nullptr;

    // Afstand til nærmeste anker (med hvert ankers egen kalibrering)
    float nearest = DISTANCE_MAX_M;
    for (uint8_t i = 0; i < ANCHOR_COUNT; i++) {
        if (!snap.hasAnchor[i]) continue;
        const float d = rssiToDistance(snap.medianRssi[i], ANCHORS[i]);
        if (d < nearest) nearest = d;
    }

    if (nearest > POSITION_MAX_NEAREST_M) {
        rejectedWeak++;
        return "langt fra alle ankre";
    }
    if (pos.outsideM > POSITION_MAX_OUTSIDE_M) {
        rejectedOutside++;
        return "uden for området";
    }
    if (pos.errorM > POSITION_MAX_ERROR_M) {
        rejectedError++;
        return "for stor err (målingerne modsiger hinanden)";
    }
    return nullptr;
}

// ---------- Positionsberegning ----------
// {"id":"7c1e09ab","ts":"2026-11-30T10:15:03Z","x":2.41,"y":1.07,"anchors":4,"err":0.85}
void computeAndPublish(const DeviceSnapshot& snap) {
    if (snap.anchorCount < MIN_ANCHORS_FOR_FIX) return;

    AnchorDistance input[ANCHOR_COUNT];
    uint8_t n = 0;
    for (uint8_t i = 0; i < ANCHOR_COUNT; i++) {
        if (!snap.hasAnchor[i]) continue;
        input[n++] = {ANCHORS[i].x, ANCHORS[i].y, rssiToDistance(snap.medianRssi[i], ANCHORS[i])};
    }

    PositionResult pos;
    if (!estimatePosition(input, n, POSITION_METHOD, pos)) return;

    const char* reject = filterReason(snap, pos);

    if (DEBUG_LOG) {
        Serial.printf("Position %s: (%.2f, %.2f) rå (%.2f, %.2f) err %.2f m | afstande:",
                      snap.id, pos.x, pos.y, pos.rawX, pos.rawY, pos.errorM);
        for (uint8_t i = 0; i < ANCHOR_COUNT; i++) {
            if (snap.hasAnchor[i]) {
                Serial.printf(" A%u %.1fdBm=%.2fm", ANCHORS[i].id, snap.medianRssi[i],
                              rssiToDistance(snap.medianRssi[i], ANCHORS[i]));
            }
        }
        Serial.printf(reject ? " | AFVIST: %s\n" : "\n", reject);
    }
    if (reject) return;

    // Uden tidsstempel kan data ikke bruges til statistik pr. time - send ikke
    char ts[25];
    if (!isoTimestamp(ts, sizeof(ts))) {
        if (!warnedNoTime) {
            Serial.println(F("Position: ingen NTP-tid - positioner sendes ikke til MQTT."));
            warnedNoTime = true;
        }
        return;
    }

    char payload[160];
    snprintf(payload, sizeof(payload),
             "{\"id\":\"%s\",\"ts\":\"%s\",\"x\":%.2f,\"y\":%.2f,\"anchors\":%u,\"err\":%.2f}",
             snap.id, ts, pos.x, pos.y, n, pos.errorM);
    if (mqttPublish(MQTT_TOPIC_POSITION, payload)) positionsSent++;
}

// ---------- MQTT: status ----------
// anchor_age_s: sekunder siden hvert anker sidst blev hørt (-1 = aldrig)
void publishStatus() {
    char ts[25];
    isoTimestamp(ts, sizeof(ts));

    char ages[64] = "";
    char lost[64] = "";
    size_t aLen = 0, lLen = 0;
    for (uint8_t i = 0; i < ANCHOR_COUNT; i++) {
        const AnchorState& s = anchorState[i];
        const long age = s.seen ? static_cast<long>((millis() - s.lastSeenMs) / 1000) : -1;
        aLen += snprintf(ages + aLen, sizeof(ages) - aLen, "%s%ld", i ? "," : "", age);
        lLen += snprintf(lost + lLen, sizeof(lost) - lLen, "%s%lu", i ? "," : "", s.lost);
    }

    char payload[480];
    snprintf(payload, sizeof(payload),
             "{\"node\":\"gateway\",\"ts\":\"%s\",\"uptime_s\":%lu,\"wifi_rssi\":%d,\"channel\":%d,"
             "\"devices\":%u,\"tracked\":%u,\"positions_sent\":%lu,"
             "\"pos_rejected_outside\":%lu,\"pos_rejected_err\":%lu,\"pos_rejected_weak\":%lu,"
             "\"anchor_age_s\":[%s],\"anchor_lost\":[%s],\"rejected\":%lu,\"espnow_dropped\":%lu}",
             ts, millis() / 1000, static_cast<int>(WiFi.RSSI()), static_cast<int>(WiFi.channel()),
             idRegistryCount(), storeCount(), positionsSent,
             rejectedOutside, rejectedError, rejectedWeak,
             ages, lost, rejectedMessages, espnowDroppedCount());
    mqttPublish(MQTT_TOPIC_STATUS, payload);
}

}  // namespace

void setup() {
    Serial.begin(SERIAL_BAUD);
    delay(500);

    WiFi.mode(WIFI_STA);  // Nødvendig for at MAC-adressen kan aflæses
    printNodeInfo();

    while (!wifiConnect()) {
        delay(2000);
    }
    // Strømsparetilstand får radioen til at "sove" mellem routerens beacons,
    // så ESP-NOW-beskeder fra ankrene går tabt. Gatewayen skal altid lytte.
    WiFi.setSleep(false);

    serverLookup();  // Finder Raspberry Pi'en (f.eks. simoncasper-pi.local) og viser dens IP
    timeSync();      // Fortsætter uden tid, hvis NTP ikke svarer (ts bliver tom)
    mqttBegin();

    if (!espnowBegin(true)) {
        Serial.println(F("FEJL: ESP-NOW kunne ikke starte."));
    }
    addAnchorPeers();
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println(F("WiFi: forbindelsen tabt, genforbinder ..."));
        wifiConnect();
    }

    mqttLoop();
    handleEspNow();

    if (millis() - lastMaintainMs >= MAINTAIN_INTERVAL_MS) {
        lastMaintainMs = millis();
        idRegistryMaintain();
    }

    if (millis() - lastPositionMs >= POSITION_INTERVAL_MS) {
        lastPositionMs = millis();
        storeExpire(millis());
        storeForEachUpdated(millis(), computeAndPublish);
    }

    if (mqttConnected() && (firstStatus || millis() - lastStatusMs >= MQTT_STATUS_INTERVAL_MS)) {
        firstStatus  = false;
        lastStatusMs = millis();
        publishStatus();
    }
}
