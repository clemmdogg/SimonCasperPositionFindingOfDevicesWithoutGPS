# Datasikkerhed og persondata

Systemet registrerer telefoner, som tilhører mennesker. Derfor behandler det persondata, selvom vi aldrig
ser et navn. Dokumentet besvarer checklistens spørgsmål og beskriver, hvordan data er beskyttet.
Sidst er der en ærlig liste over de svagheder, der stadig er.

---

## Følsomhed

### Hvad er personlige data?
Persondata er enhver oplysning om en **identificeret eller identificerbar** fysisk person
(GDPR art. 4, nr. 1). Det er ikke kun navn og CPR-nummer. Også **online identifikatorer**
(f.eks. IP- og MAC-adresser) og **lokaliseringsdata** nævnes direkte, fordi de kan føres tilbage til
en person, især når de kombineres med andre oplysninger.

- **Pseudonyme data** (en identifikator erstattet af en kode, hvor koblingen findes et sted) er
  stadig persondata.
- **Anonyme data** (hvor ingen med rimelige midler kan finde tilbage til personen) er ikke persondata.

### Hvad er risikoen ved at behandle andre folks personlige data?
- **Overvågning:** Positioner over tid viser, hvor en person opholder sig, hvornår og hvor længe.
  Det kan afsløre vaner, hvem man er sammen med, eller hvornår man ikke er til stede.
- **Genkendelse:** En MAC-adresse er (næsten) fast for en telefon på et netværk. Gemmes den, kan
  samme person genkendes dag efter dag, og den kan kobles med andre systemer (f.eks. routerens log
  med brugernavne).
- **Læk:** Data, der først er gemt, kan blive stjålet, delt ved en fejl eller brugt til noget andet
  end planlagt.
- **Manglende viden:** De personer, der registreres, ved det ikke. De har ikke sagt ja og kan ikke
  sige nej. Det strider mod GDPR's krav om gennemsigtighed.
- For os som projekt: **ansvar** for at overholde GDPR (lovligt grundlag, information, sletning, sikkerhed).

### I hvor høj grad er de data, projektet benytter, personlige?

| Data | Hvor | Personligt? |
|---|---|---|
| **MAC-adresse** | Ankrenes og gatewayens RAM, krypteret ESP-NOW | **Ja**. En identifikator for telefonen og dermed ejeren. Ankeret har den i højst ét sekund. Gatewayen har den i højst 10 min uden aktivitet, og den gemmes aldrig |
| **Tilfældigt id** | MQTT, CSV | **Pseudonym**, mens koblingen MAC → id findes i gatewayens RAM (op til 10 min/til midnat). **Anonymt** derefter: id'et er tilfældigt (`esp_random`) og ikke en hash, så det kan ikke regnes tilbage til MAC'en |
| **RSSI pr. anker** (`raw`) | MQTT | Ikke personligt i sig selv, men sammen med id'et viser det, hvor telefonen er |
| **Position + tidsstempel** | MQTT, CSV | **Lokaliseringsdata**. Sammen med id'et et bevægelsesmønster for én person i en periode |
| **Antal telefoner, ankerstatus** | MQTT (`status`) | Nej, kun tal |

Vi har bevidst valgt **tilfældige id'er frem for hashing af MAC'en**. En hash er kun pseudonymisering:
der findes så få mulige MAC-adresser, at man kan prøve dem alle og finde den, der giver samme hash.

### Er data mere personlige, når de beriges?
**Ja.** Den rå måling ("en telefon med RSSI −60 dBm") siger meget lidt. Hvert berigelsestrin gør data
mere personlige:

1. **Position** i stedet for RSSI: nu ved vi, *hvor* i lokalet nogen er.
2. **Tidsstempel**: nu ved vi, *hvornår*.
3. **Samme id over tid**: positionerne bliver til en **rute**. Man kan se, hvor længe nogen sad hvor,
   og hvem der var tæt på hinanden.
4. **Kombination med andre kilder** (skema, kamera, hvem der sidder ved hvilket bord): så kan id'et
   ofte kobles til en bestemt person, også selvom id'et er tilfældigt.

Derfor begrænser vi, hvor længe samme id bruges: id'et skifter efter 10 min uden aktivitet, ved midnat
og ved genstart. En rute kan højst følges i ét døgn, og normalt kortere.

### Hvor længe er der brug for at have personlige data i projektet?

| Data | Opbevares | Begrundelse |
|---|---|---|
| MAC-adresse i ankeret | ≤ 1 sekund | Sendes til gatewayen og glemmes |
| Koblingen MAC → id i gatewayen | ≤ 10 min uden aktivitet, slettes ved midnat (UTC) og ved genstart | Nok til at følge en telefon, mens den er i lokalet. Posten overskrives med nuller, når den slettes |
| MQTT-beskeder | Gemmes ikke af brokeren | Leveres kun til forbundne modtagere |
| CSV-filer | 30 dage (`retention_days`), slettes automatisk | Nok til at lave statistik og sammenligne forsøg. Kan sættes ned |

Til **statistik** (hvor mange var i lokalet, hvor opholder man sig mest) er det ikke nødvendigt at vide,
*hvem* nogen er. Det er heller ikke nødvendigt at følge samme person over flere dage. Derfor er der ingen
grund til at gemme MAC-adresser eller faste id'er (**dataminimering**, GDPR art. 5).

### Lovligt grundlag og information
- **Under forsøgene** har vi brugt en **whitelist** (`USE_WHITELIST = true`), så kun vores egne telefoner
  blev behandlet. Alle andre telefoner blev sorteret fra i ankeret, inden noget blev sendt.
- **I drift uden whitelist** registreres alle telefoner på netværket. Så skal de berørte **informeres**,
  f.eks. med et skilt ved døren om, hvad der registreres, hvorfor, hvor længe og hvem der er ansvarlig
  (GDPR art. 13). Behandlingen skal have et lovligt grundlag, f.eks. samtykke eller en legitim interesse,
  der vejer tungere end personernes interesse i ikke at blive registreret.
- **BSSID-filteret** begrænser registreringen til telefoner på vores eget netværk. Forbipasserende og
  naboens netværk registreres ikke.

---

## Beskyttelse

### Hvem kan få adgang?

| Hvem | Adgang | Hvordan |
|---|---|---|
| Gatewayen | **Skrive** til `elever/casper/positioning/#` | MQTT-bruger `gateway` |
| CSV-loggeren | **Læse** positioner | MQTT-bruger `logger` |
| Displayet | **Læse** positioner og status | MQTT-bruger `display` |
| Fejlsøgning (os) | **Læse** alt under projektet, også `raw` | MQTT-bruger `admin` |
| Administrator af Pi'en | CSV-filer, konfiguration, nøgler | SSH-login som `simoncasper` (med sudo) |
| Alle andre | **Ingen** | Login kræves, ingen anonyme brugere |

Hver bruger har **kun de rettigheder, den skal bruge** (mindste privilegium, `/etc/mosquitto/acl`).
Gatewayen kan ikke læse, og programmerne på Pi'en kan ikke skrive. Et lækket password til `display`
kan derfor ikke bruges til at sende falske positioner.

### Hvor svært er det for udenforstående at skaffe sig adgang til data?

| Angrebsflade | Beskyttelse |
|---|---|
| MQTT-brokeren fra netværket | Login (passwords gemt som hash af Mosquitto), ACL, kun port 8883 med TLS. Port 1883 lytter kun på `127.0.0.1` og kan ikke nås udefra |
| Falsk server (man-in-the-middle) | Gatewayen tjekker serverens certifikat mod vores egen CA (`MQTT_CA_CERT`). Uden CA'ens private nøgle kan ingen lave et gyldigt certifikat |
| Falske målinger fra en fremmed ESP32 | ESP-NOW er krypteret, og gatewayen tager kun imod de fire kendte ankre. Uden nøglen kan beskeder ikke dekrypteres eller laves |
| CSV-filerne på Pi'en | Kræver login på Pi'en. Mappen `/var/lib/positioning` er kun læsbar for servicens bruger (`StateDirectoryMode=0750`) |
| Hemmeligheder i koden | `secrets.h` (WiFi, MQTT, ESP-NOW-nøgler), `config.toml` (passwords) og `certs/out/` (private nøgler) er i `.gitignore`. GitHub-repo'et er offentligt, men indeholder ingen hemmeligheder |
| WiFi-netværket | WPA2 på routeren |

### Eller at lytte med?

| Forbindelse | Kan andre lytte med? |
|---|---|
| Telefon → router | Telefonens egen WiFi-trafik er krypteret med WPA2, men **afsenderens MAC og signalstyrke kan ses af alle**. Det er netop sådan, vores ankre virker. Enhver med en bærbar eller ESP32 kan gøre det samme. Systemet skaber ikke den risiko, men samler den |
| Anker → gateway | **Nej**, ESP-NOW er krypteret med AES (CCMP), og nøglerne findes kun i enhederne. Ukrypteret ville systemet selv udsende alle MAC-adresser i lokalet |
| Gateway → Pi | **Nej**, MQTT over TLS 1.2 og WPA2 på WiFi'et. Kun id'er og positioner, aldrig MAC'er |
| Inde på Pi'en | Programmerne bruger `127.0.0.1` uden TLS. Trafikken forlader aldrig maskinen |
| Serial/USB | Med `DEBUG_LOG = true` skriver ankrene MAC-adresser til USB-porten. Kun den, der sidder med kablet, kan se dem (se svagheder) |

---

## Kendte svagheder og hvad der bør gøres

| Svaghed | Risiko | Løsning |
|---|---|---|
| **ESP-NOW-nøglerne er skabelonværdier** under udvikling | Andre med samme skabelon kan dekryptere | **Skiftes før drift** til tilfældige værdier i `secrets.h`, og alle fem ESP32'er uploades |
| `DEBUG_LOG = true` | MAC'er skrives til Serial på ankrene | Sæt `false` i drift |
| Samme password til flere MQTT-brugere under test | Én lækket kode giver flere roller | Eget, stærkt password pr. bruger |
| Ingen flash-kryptering på ESP32 | Den, der stjæler en ESP32, kan læse nøglerne i flashen | Flash-kryptering og secure boot (ESP-IDF), eller nye nøgler hvis en enhed forsvinder |
| SD-kortet i Pi'en er ikke krypteret | Den, der tager kortet, kan læse CSV-filerne | Fysisk sikring af Pi'en, kortere `retention_days` |
| SSH med password | Gætteangreb fra netværket | SSH-nøgler, slå password-login fra |
| Gateway logger ind med password (ikke klientcertifikat) | Et lækket gateway-password lader andre sende data | Klientcertifikater i Mosquitto (`require_certificate`) |
| Id'et er det samme i op til et døgn | Bevægelsesmønster kan følges hele dagen, hvis telefonen hele tiden er aktiv | Kortere `ID_EXPIRY_MS`, eller nyt id hver time |
| Ingen information til de registrerede | Brud på gennemsigtighed (GDPR) | Skilt ved lokalet, eller whitelist så kun deltagere registreres |
