/**
 * id_registry.h – Oversætter MAC-adresser til tilfældige id'er.
 *
 * Id'et genereres med ESP32'ens hardware-tilfældighedsgenerator og har ingen
 * matematisk forbindelse til MAC'en, så det kan ikke regnes baglæns (som en hash kan).
 *
 * Koblingen MAC -> id findes KUN i RAM her og slettes når:
 *   - enheden ikke er set i ID_EXPIRY_MS,
 *   - tabellen er fuld (den længst inaktive slettes),
 *   - datoen skifter (ID_ROTATE_DAILY, kræver NTP-tid),
 *   - gatewayen genstarter.
 * Derefter er de udsendte id'er reelt anonyme.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

constexpr size_t DEVICE_ID_LEN = 9;  // 8 hex-tegn + '\0', f.eks. "7c1e09ab"

/// Finder id'et for en MAC – opretter et nyt tilfældigt id hvis MAC'en er ukendt.
/// Opdaterer samtidig "sidst set". idOut skal have plads til DEVICE_ID_LEN tegn.
void idRegistryLookup(const uint8_t* mac, char* idOut);

/// Sletter udløbne poster og laver daglig rotation. Kald jævnligt fra loop().
void idRegistryMaintain();

/// Antal enheder i tabellen lige nu.
uint16_t idRegistryCount();
