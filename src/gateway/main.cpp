/**
 * Gateway – samler målinger fra ankrene og sender positioner til MQTT.
 *
 * Opgaver (implementeres i kommende forsøg):
 *   1. Modtage {anker_id, mac, rssi} fra ankrene over krypteret ESP-NOW.
 *   2. Oversætte MAC til et tilfældigt id (id-registry i RAM med udløb).
 *   3. Filtrere RSSI, omregne til afstand og beregne (x, y).
 *   4. Sende {id, ts, x, y, anchors} til MQTT_TOPIC_POSITION.
 */
#include <Arduino.h>
#include <WiFi.h>

#include "config.h"
#include "node_info.h"

void setup() {
    Serial.begin(SERIAL_BAUD);
    delay(500);

    WiFi.mode(WIFI_STA);  // Nødvendig for at MAC-adressen kan aflæses
    printNodeInfo();

    // TODO: forbind til WIFI_SSID og kontrollér at kanalen = WIFI_CHANNEL
    // TODO: start ESP-NOW-modtagelse
    // TODO: NTP-tid og MQTT-forbindelse
}

void loop() {
}
