#include "espnow_link.h"

#include <Arduino.h>
#include <esp_now.h>
#include <freertos/queue.h>

#include <atomic>

#include "config.h"

static_assert(sizeof(ESPNOW_PMK) - 1 == ESP_NOW_KEY_LEN, "ESPNOW_PMK i secrets.h skal være præcis 16 tegn");
static_assert(sizeof(ESPNOW_LMK) - 1 == ESP_NOW_KEY_LEN, "ESPNOW_LMK i secrets.h skal være præcis 16 tegn");

namespace {

constexpr size_t RECEIVE_QUEUE_LENGTH = 16;

QueueHandle_t         receiveQueue = nullptr;
std::atomic<uint32_t> dropped{0};

void handleReceive(const uint8_t* sender, const uint8_t* data, int len) {
    if (receiveQueue == nullptr || len <= 0 || static_cast<size_t>(len) > ESPNOW_MAX_PAYLOAD) return;

    EspNowPacket pkt;
    memcpy(pkt.sender, sender, MAC_LEN);
    memcpy(pkt.data, data, len);
    pkt.len = static_cast<size_t>(len);

    if (xQueueSend(receiveQueue, &pkt, 0) != pdTRUE) dropped++;
}

// Callback-signaturen er ændret i Arduino-ESP32 core 3 (ESP-IDF 5).
#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onReceive(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
    handleReceive(info->src_addr, data, len);
}
#else
void onReceive(const uint8_t* mac, const uint8_t* data, int len) {
    handleReceive(mac, data, len);
}
#endif

}  // namespace

bool espnowBegin(bool enableReceive) {
    if (esp_now_init() != ESP_OK) {
        Serial.println(F("ESP-NOW: init fejlede"));
        return false;
    }
    if (ESPNOW_USE_ENCRYPTION &&
        esp_now_set_pmk(reinterpret_cast<const uint8_t*>(ESPNOW_PMK)) != ESP_OK) {
        Serial.println(F("ESP-NOW: kunne ikke sætte PMK"));
        return false;
    }

    if (enableReceive) {
        receiveQueue = xQueueCreate(RECEIVE_QUEUE_LENGTH, sizeof(EspNowPacket));
        if (receiveQueue == nullptr) return false;
        if (esp_now_register_recv_cb(onReceive) != ESP_OK) return false;
    }

    Serial.printf("ESP-NOW: startet (%s)\n", ESPNOW_USE_ENCRYPTION ? "krypteret" : "UKRYPTERET");
    return true;
}

bool espnowAddPeer(const uint8_t* mac) {
    if (esp_now_is_peer_exist(mac)) return true;

    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, mac, MAC_LEN);
    peer.channel = 0;            // 0 = den kanal radioen står på nu
    peer.ifidx   = WIFI_IF_STA;
    peer.encrypt = ESPNOW_USE_ENCRYPTION;
    if (ESPNOW_USE_ENCRYPTION) {
        memcpy(peer.lmk, ESPNOW_LMK, ESP_NOW_KEY_LEN);
    }

    const esp_err_t err = esp_now_add_peer(&peer);
    if (err != ESP_OK) {
        char macStr[18];
        macToString(mac, macStr, sizeof(macStr));
        Serial.printf("ESP-NOW: kunne ikke tilføje peer %s (%s)\n", macStr, esp_err_to_name(err));
        return false;
    }
    return true;
}

bool espnowSend(const uint8_t* mac, const void* data, size_t len) {
    return esp_now_send(mac, static_cast<const uint8_t*>(data), len) == ESP_OK;
}

bool espnowReceive(EspNowPacket& out, TickType_t waitTicks) {
    if (receiveQueue == nullptr) return false;
    return xQueueReceive(receiveQueue, &out, waitTicks) == pdTRUE;
}

uint32_t espnowDroppedCount() {
    return dropped;
}
