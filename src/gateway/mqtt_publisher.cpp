#include "mqtt_publisher.h"

#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "config.h"

namespace {

WiFiClient       plainClient;
WiFiClientSecure tlsClient;
PubSubClient     mqtt;
uint32_t         lastAttemptMs = 0;
bool             firstAttempt  = true;

/// Oversætter PubSubClient's statuskoder til tekst, så fejl er lette at forstå.
const char* stateText(int state) {
    switch (state) {
        case MQTT_CONNECTION_TIMEOUT:      return "timeout (server svarer ikke - forkert IP/port, eller TLS-fejl?)";
        case MQTT_CONNECTION_LOST:         return "forbindelsen blev tabt";
        case MQTT_CONNECT_FAILED:          return "TCP/TLS-forbindelse fejlede (forkert IP/port, firewall eller TLS-fejl)";
        case MQTT_DISCONNECTED:            return "ikke forbundet";
        case MQTT_CONNECTED:               return "forbundet";
        case MQTT_CONNECT_BAD_PROTOCOL:    return "serveren understøtter ikke MQTT 3.1.1";
        case MQTT_CONNECT_BAD_CLIENT_ID:   return "client-id afvist";
        case MQTT_CONNECT_UNAVAILABLE:     return "serveren er utilgængelig";
        case MQTT_CONNECT_BAD_CREDENTIALS: return "forkert brugernavn/password";
        case MQTT_CONNECT_UNAUTHORIZED:    return "ikke autoriseret (tjek bruger/ACL)";
        default:                           return "ukendt fejl";
    }
}

void tryConnect() {
    Serial.printf("MQTT: forbinder til %s:%d (%s) som \"%s\" ...\n",
                  MQTT_HOST, MQTT_PORT, MQTT_USE_TLS ? "TLS" : "ukrypteret", MQTT_USER);

    if (mqtt.connect(MQTT_CLIENT_ID, MQTT_USER, MQTT_PASSWORD)) {
        Serial.println(F("MQTT: forbundet."));
    } else {
        Serial.printf("MQTT: fejl %d - %s\n", mqtt.state(), stateText(mqtt.state()));
        if (MQTT_USE_TLS) {
            char err[100];
            if (tlsClient.lastError(err, sizeof(err)) != 0) {
                Serial.printf("      TLS: %s\n", err);
            }
        }
    }
}

}  // namespace

void mqttBegin() {
    if (MQTT_USE_TLS) {
#ifdef MQTT_CA_CERT
        tlsClient.setCACert(MQTT_CA_CERT);
#else
        // Krypteret, men serverens certifikat verificeres ikke. Kun til test.
        tlsClient.setInsecure();
        Serial.println(F("MQTT: ADVARSEL - MQTT_CA_CERT ikke sat, serverens certifikat verificeres ikke."));
#endif
        mqtt.setClient(tlsClient);
    } else {
        mqtt.setClient(plainClient);
    }

    mqtt.setServer(MQTT_HOST, MQTT_PORT);
    mqtt.setBufferSize(MQTT_BUFFER_SIZE);
}

void mqttLoop() {
    if (WiFi.status() != WL_CONNECTED) return;

    if (!mqtt.connected()) {
        if (firstAttempt || millis() - lastAttemptMs >= MQTT_RECONNECT_MS) {
            firstAttempt  = false;
            lastAttemptMs = millis();
            tryConnect();
        }
        return;
    }
    mqtt.loop();
}

bool mqttConnected() {
    return mqtt.connected();
}

bool mqttPublish(const char* topic, const char* payload, bool retained) {
    if (!mqtt.connected()) return false;
    const bool ok = mqtt.publish(topic, payload, retained);
    if (DEBUG_LOG) {
        Serial.printf("MQTT -> %s: %s %s\n", topic, payload, ok ? "" : "(FEJLEDE)");
    }
    return ok;
}
