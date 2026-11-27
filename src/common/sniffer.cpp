#include "sniffer.h"

#include <Arduino.h>
#include <esp_wifi.h>
#include <freertos/queue.h>

#include <atomic>

// ---------- 802.11 header ----------
// Byte 0:     protocol (2 bit), type (2 bit), subtype (4 bit)
// Byte 1:     flags – bit 0 = ToDS, bit 1 = FromDS
// Byte 4-9:   addr1
// Byte 10-15: addr2 (afsender / transmitter)
// Byte 16-21: addr3
namespace {

constexpr size_t  HEADER_MIN_LEN = 24;
constexpr size_t  QUEUE_LENGTH   = 64;
constexpr uint8_t TYPE_MGMT      = 0;
constexpr uint8_t TYPE_DATA      = 2;
constexpr uint8_t SUBTYPE_BEACON = 8;

QueueHandle_t queue = nullptr;
uint8_t bssid[MAC_LEN];
bool    useBssidFilter = false;
uint8_t ignored[MAC_LEN];
bool    useIgnore = false;

std::atomic<uint32_t> statReceived{0};
std::atomic<uint32_t> statAccepted{0};
std::atomic<uint32_t> statDropped{0};

/**
 * Finder netværkets BSSID ud fra ToDS/FromDS.
 * Returnerer nullptr for pakker hvor afsenderen ikke er en klient.
 */
const uint8_t* clientFrameBssid(const uint8_t* hdr, uint8_t type, uint8_t subtype) {
    const uint8_t* addr1 = hdr + 4;
    const uint8_t* addr3 = hdr + 16;
    const bool toDs   = hdr[1] & 0x01;
    const bool fromDs = hdr[1] & 0x02;

    if (type == TYPE_DATA) {
        // Kun klient -> router (ToDS=1, FromDS=0). Her er addr1 = BSSID, addr2 = klient.
        // Router -> klient (FromDS=1) har routeren som afsender, så RSSI er forkert.
        if (toDs && !fromDs) return addr1;
        return nullptr;
    }
    if (type == TYPE_MGMT) {
        // Management: addr3 = BSSID. Beacons sendes af routeren og springes over.
        if (subtype == SUBTYPE_BEACON) return nullptr;
        return addr3;
    }
    return nullptr;  // Control-rammer (ACK, RTS ...) har ikke en brugbar afsender
}

void onPacket(void* buf, wifi_promiscuous_pkt_type_t pktType) {
    statReceived++;

    const auto* pkt = static_cast<const wifi_promiscuous_pkt_t*>(buf);
    if (pkt->rx_ctrl.sig_len < HEADER_MIN_LEN) return;

    const uint8_t* hdr     = pkt->payload;
    const uint8_t  type    = (hdr[0] >> 2) & 0x03;
    const uint8_t  subtype = (hdr[0] >> 4) & 0x0F;
    const uint8_t* sender  = hdr + 10;

    const uint8_t* frameBssid = clientFrameBssid(hdr, type, subtype);
    if (frameBssid == nullptr) return;
    if (macIsMulticast(sender)) return;

    if (useBssidFilter) {
        if (!macEquals(frameBssid, bssid)) return;  // Andet netværk
        if (macEquals(sender, bssid)) return;       // Routeren selv
    }
    if (useIgnore && macEquals(sender, ignored)) return;

    SniffedFrame frame;
    memcpy(frame.mac, sender, MAC_LEN);
    frame.rssi        = pkt->rx_ctrl.rssi;
    frame.timestampMs = millis();
    frame.frameType   = type;

    statAccepted++;
    if (xQueueSend(queue, &frame, 0) != pdTRUE) {
        statDropped++;
    }
}

}  // namespace

bool snifferBegin(uint8_t channel, const uint8_t* bssidFilter, const uint8_t* ignoreMac) {
    if (queue == nullptr) {
        queue = xQueueCreate(QUEUE_LENGTH, sizeof(SniffedFrame));
        if (queue == nullptr) return false;
    }

    useBssidFilter = bssidFilter != nullptr;
    if (useBssidFilter) memcpy(bssid, bssidFilter, MAC_LEN);

    useIgnore = ignoreMac != nullptr && !macIsZero(ignoreMac);
    if (useIgnore) memcpy(ignored, ignoreMac, MAC_LEN);

    wifi_promiscuous_filter_t filter = {};
    filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA;

    if (esp_wifi_set_promiscuous_filter(&filter) != ESP_OK) return false;
    if (esp_wifi_set_promiscuous_rx_cb(&onPacket) != ESP_OK) return false;
    if (esp_wifi_set_promiscuous(true) != ESP_OK) return false;
    if (esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE) != ESP_OK) return false;
    return true;
}

bool snifferRead(SniffedFrame& out, TickType_t waitTicks) {
    if (queue == nullptr) return false;
    return xQueueReceive(queue, &out, waitTicks) == pdTRUE;
}

SnifferStats snifferGetStats() {
    return {statReceived, statAccepted, statDropped};
}
