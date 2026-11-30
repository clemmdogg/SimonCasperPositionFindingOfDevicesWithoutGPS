/**
 * mqtt_publisher.h – Forbindelse til MQTT-brokeren og afsendelse af beskeder.
 *
 * Kapsler PubSubClient ind, så resten af gatewayen kun kender publish().
 * Skal MQTT udskiftes (f.eks. med HTTP), er det kun denne fil der skal ændres.
 */
#pragma once

#include <stdint.h>

/// Klargør klienten (TLS/ukrypteret, server, buffer). Kald én gang i setup().
void mqttBegin();

/// Holder forbindelsen i live og genforbinder ved behov. Kald i hver loop().
void mqttLoop();

bool mqttConnected();

/// Sender en besked. Returnerer false hvis der ikke er forbindelse eller beskeden er for stor.
bool mqttPublish(const char* topic, const char* payload, bool retained = false);
