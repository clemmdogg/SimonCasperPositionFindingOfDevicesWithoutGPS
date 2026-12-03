# Raspberry Pi: MQTT-server, NTP, CSV-log og Sense HAT

Raspberry Pi'en er systemets server:

```
ESP32-gateway ──TLS (8883)──► Mosquitto (MQTT-broker) ──► csv_logger     → CSV-filer (én pr. dag)
      ▲                              │                └──► sense_display  → 8x8 LED på Sense HAT
      └────────── NTP (tid) ◄── chrony
```

| Del | Program | Opgave |
|---|---|---|
| MQTT-broker | Mosquitto | Modtager data fra gatewayen over TLS. Login + adgangsregler (ACL) pr. bruger. |
| Tidsserver | chrony | Giver gatewayen tid (NTP), så tidsstemplerne er rigtige. |
| CSV-log | `app/csv_logger.py` | Gemmer hver position som en række i `/var/lib/positioning/positions-ÅÅÅÅ-MM-DD.csv`. |
| Display | `app/sense_display.py` | Tænder lampen i det felt, hvor en telefon er. |

Dataformatet (topics, JSON-felter, CSV-kolonner) er beskrevet i [../docs/dataformat.md](../docs/dataformat.md).

## Mapper

```
raspberrypi/
  certs/make_certs.sh          Laver CA og servercertifikat (TLS)
  mosquitto/positioning.conf   Mosquitto-konfiguration     -> /etc/mosquitto/conf.d/
  mosquitto/acl.example        Adgangsregler               -> /etc/mosquitto/acl
  chrony/positioning.conf      NTP-server                  -> /etc/chrony/conf.d/
  app/common.py                Fælles kode: config, MQTT, parsing
  app/csv_logger.py            CSV-log
  app/sense_display.py         Sense HAT-visning
  app/config.example.toml      Skabelon -> app/config.toml (passwords, stier, farver)
  systemd/*.service            Starter programmerne automatisk ved boot
```

## Krav

- Raspberry Pi 3, 4 eller 5 med **Raspberry Pi OS Bookworm** (eller nyere) og Python 3.11+.
- Sense HAT monteret på GPIO-stikket.
- Pi'en på samme netværk som ESP32-gatewayen.

---

## Opsætning

Kommandoerne køres i en terminal på Pi'en (direkte eller via `ssh`).

### 1. Værtsnavn

Pi'en får sin IP via DHCP som alle andre enheder. Gatewayen finder den i stedet på
**værtsnavnet** `simoncasper-pi.local` (mDNS), så IP'en gerne må skifte. TLS-certifikatet
udstedes også til navnet.

```bash
sudo hostnamectl set-hostname simoncasper-pi
sudo reboot
```

(Eller: `sudo raspi-config` → *System Options* → *Hostname*.)

**Test fra PC'en** (på samme WiFi): `ping simoncasper-pi.local` – svarer Pi'en, virker mDNS på netværket.

Svarer den ikke, blokerer netværket sandsynligvis multicast. Så brug Pi'ens IP i stedet:
`MQTT_HOST` = IP'en i `secrets.h`, og giv IP'en med til `make_certs.sh` i trin 4. Pi'en skal så
have en fast IP (DHCP-reservation i routeren), ellers skal begge dele rettes, hver gang IP'en skifter.

### 2. Installér pakker

```bash
sudo apt update
sudo apt install -y mosquitto mosquitto-clients chrony python3-paho-mqtt sense-hat git
```

### 3. Hent projektet til `/opt/positioning`

```bash
sudo git clone <repo-url> /opt/positioning
sudo chown -R $USER: /opt/positioning
```

(Uden git: kopiér projektmappen til `/opt/positioning` med `scp` eller USB.)

### 4. TLS-certifikater

```bash
cd /opt/positioning/raspberrypi/certs
chmod +x make_certs.sh
./make_certs.sh simoncasper-pi.local
```

Scriptet laver en CA og et servercertifikat til `simoncasper-pi.local` i `out/` og **udskriver til
sidst `#define MQTT_HOST ...` og `#define MQTT_CA_CERT ...`**. Gem det – det skal ind i
gatewayens `secrets.h` (trin 9). (Skal der også kunne forbindes med IP: `./make_certs.sh simoncasper-pi.local <IP>`.)

Installér certifikaterne til Mosquitto:

```bash
sudo install -d -m 750 -o root -g mosquitto /etc/mosquitto/certs
sudo install -m 644 out/ca.crt out/server.crt /etc/mosquitto/certs/
sudo install -m 640 -o root -g mosquitto out/server.key /etc/mosquitto/certs/
```

`out/ca.key` er CA'ens hemmelige nøgle. Den bliver på Pi'en (mappen `out/` er i `.gitignore`).
Ændres værtsnavnet, køres `make_certs.sh` igen – CA'en genbruges, så gatewayen behøver ikke
nyt CA-certifikat (kun nyt `MQTT_HOST`).

### 5. Mosquitto (MQTT-broker)

```bash
cd /opt/positioning/raspberrypi/mosquitto
sudo cp positioning.conf /etc/mosquitto/conf.d/
sudo cp acl.example /etc/mosquitto/acl

# Opret brugere (du bliver spurgt om et password til hver). -c opretter filen – kun første gang!
sudo mosquitto_passwd -c /etc/mosquitto/passwd gateway
sudo mosquitto_passwd /etc/mosquitto/passwd logger
sudo mosquitto_passwd /etc/mosquitto/passwd display
sudo mosquitto_passwd /etc/mosquitto/passwd admin

sudo chown root:mosquitto /etc/mosquitto/passwd /etc/mosquitto/acl
sudo chmod 640 /etc/mosquitto/passwd /etc/mosquitto/acl
sudo systemctl restart mosquitto
sudo systemctl status mosquitto        # skal være "active (running)"
```

| Bruger | Bruges af | Rettigheder (acl) |
|---|---|---|
| `gateway` | ESP32-gatewayen | Skrive `elever/casper/positioning/#` |
| `logger` | csv_logger | Læse `.../position` |
| `display` | sense_display | Læse `.../position` |
| `admin` | Fejlsøgning fra PC/Pi | Læse `elever/casper/positioning/#` |

**Test** (i et ekstra terminalvindue – lyt med på alt):

```bash
mosquitto_sub -h simoncasper-pi.local -p 8883 --cafile /etc/mosquitto/certs/ca.crt \
    -u admin -P '<admin-password>' -t 'elever/casper/positioning/#' -v
```

### 6. NTP-server (chrony)

`chrony/positioning.conf` tillader NTP fra alle lokale (private) net, så den virker, selvom
netværket skifter. Installér:

```bash
sudo cp /opt/positioning/raspberrypi/chrony/positioning.conf /etc/chrony/conf.d/
sudo systemctl restart chrony
chronyc tracking      # viser om Pi'en selv har korrekt tid
chronyc clients       # viser hvem der har spurgt (gatewayen, når den kører)
```

**OBS:** Pi'en har intet batteriur. Har den ikke internet, når den starter, bruger den tiden fra
sidste nedlukning, og så bliver tidsstemplerne forkerte. Sørg for internet ved opstart – eller
monter et RTC-modul, hvis systemet skal køre helt offline.

### 7. Programmerne (csv_logger og sense_display)

```bash
cd /opt/positioning/raspberrypi/app
cp config.example.toml config.toml
nano config.toml      # indsæt passwords for logger og display (fra trin 5)
```

Test først manuelt (stop med Ctrl+C):

```bash
sudo mkdir -p /var/lib/positioning && sudo chown $USER: /var/lib/positioning
python3 csv_logger.py
python3 sense_display.py
```

### 8. Automatisk start (systemd)

Ret `User=simoncasper` i begge `.service`-filer, hvis jeres brugernavn er et andet. Derefter:

```bash
sudo cp /opt/positioning/raspberrypi/systemd/*.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now positioning-csv positioning-display
systemctl status positioning-csv positioning-display
```

Log: `journalctl -u positioning-csv -f` og `journalctl -u positioning-display -f`

### 9. Gatewayen (på PC'en)

I `include/secrets.h`:

```cpp
#define MQTT_HOST     "simoncasper-pi.local"
#define MQTT_PORT     8883
#define MQTT_USER     "gateway"
#define MQTT_PASSWORD "<gateway-password fra trin 5>"
#define MQTT_CA_CERT \
    ...   // erstat med det afsnit make_certs.sh udskrev i trin 4
```

`NTP_SERVER` i `include/config.h` bruger automatisk `MQTT_HOST`, så Pi'en også er tidsserver.
Upload gatewayen: `pio run -e gateway -t upload -t monitor`

I Serial skal der stå:

```
Server: simoncasper-pi.local = 192.168.x.x
NTP: tid sat til ...
MQTT: forbundet.
```

---

## Sense HAT-visningen

- Kvadratet deles i 8 x 8 felter. Ved 4 x 4 m er hvert felt 0,5 x 0,5 m.
- Farve efter antal telefoner i feltet: **grøn** = 1, **gul** = 2, **rød** = 3 eller flere.
- En lampe slukker, når der ikke er kommet en position for telefonen i `timeout_s` sekunder.
  Gatewayen sender kun positioner for telefoner **inde** i kvadratet.
- `flip_y = true` viser anker 1 nederst. Passer billedet ikke med lokalet, så ret `rotation`.

Uden Sense HAT (f.eks. på en PC) tegnes gitteret i terminalen, så programmet kan testes:
`pip install paho-mqtt` og `python3 sense_display.py`.

## Fejlsøgning

| Symptom | Tjek |
|---|---|
| Gatewayen: `Server: kunne ikke finde "simoncasper-pi.local"` | Er Pi'en tændt og på samme WiFi? Virker `ping simoncasper-pi.local` fra PC'en? Hvis ikke, blokerer netværket mDNS – brug IP (se trin 1). |
| Gatewayen: `MQTT: fejl -2` / TLS-fejl | Er `MQTT_CA_CERT` det nye certifikat fra `make_certs.sh`? Er `MQTT_HOST` præcis det navn, certifikatet er lavet til? |
| Gatewayen: `forkert brugernavn/password` | `MQTT_USER`/`MQTT_PASSWORD` i `secrets.h` = brugeren `gateway` fra trin 5. |
| Gatewayen: `NTP: intet svar` | Kører chrony (`systemctl status chrony`)? |
| Ingen data i `mosquitto_sub` | `journalctl -u mosquitto` – afviser ACL'en noget? |
| csv_logger/display: `forbindelse afvist` | Passwords i `config.toml` = brugerne `logger`/`display`. |
| Ingen CSV-filer | `journalctl -u positioning-csv` – kan brugeren skrive i `data_dir`? |
| Sense HAT lyser ikke | `journalctl -u positioning-display` – står der "Bruger Sense HAT"? Er brugeren i gruppen `i2c`? |

## Sikkerhed

- **TLS** på netværket (port 8883): trafikken er krypteret, og gatewayen tjekker med CA-certifikatet,
  at den taler med den rigtige server (beskytter mod man-in-the-middle).
- **Port 1883** lytter kun på `127.0.0.1` og kan ikke nås fra netværket.
- **Login** er påkrævet for alle klienter (ingen anonyme).
- **ACL**: hver bruger har kun de rettigheder, den har brug for. Gatewayen kan ikke læse, og
  programmerne på Pi'en kan ikke skrive.
- **Hemmeligheder** (`config.toml`, `certs/out/`, `/etc/mosquitto/passwd`) er ikke i git.
- **Dataminimering**: CSV-filerne indeholder kun tilfældige id'er og slettes efter `retention_days`.

## Udbygning

- **Ny modtager** (f.eks. et heatmap eller en database): lav et nyt script, der bruger
  `common.create_client(...)` på samme måde som `csv_logger.py`, opret en ny bruger med læseret i ACL'en,
  og en ny `.service`-fil.
- **Anden lagring** (f.eks. SQLite eller InfluxDB i stedet for CSV): udskift `CsvLogger`-klassen –
  MQTT-delen er uændret.
- **Andet display**: udskift `open_display()` i `sense_display.py` – den skal blot have
  `set_pixels`, `set_rotation` og `clear`.
