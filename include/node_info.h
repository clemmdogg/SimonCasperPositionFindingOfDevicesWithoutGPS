/**
 * node_info.h – Fælles hjælpefunktioner for alle enheder (anker og gateway).
 */
#pragma once

/// Skriver enhedens rolle, NODE_ID, MAC-adresse og WiFi-kanal til Serial.
/// Brug den til at aflæse gatewayens MAC, som skal i GATEWAY_MAC i config.h.
void printNodeInfo();
