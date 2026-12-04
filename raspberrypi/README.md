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
  Makefile                     Installerer og styrer det hele (make help)
  certs/make_certs.sh          Laver CA og servercertifikat (TLS)
  mosquitto/positioning.conf   Mosquitto-konfiguration     -> /etc/mosquitto/conf.d/
  mosquitto/acl.example        Adgangsregler               -> /etc/mosquitto/acl
  chrony/positioning.conf      NTP-server                  -> /etc/chrony/conf.d/
  app/common.py                Fælles kode: config, MQTT, parsing
  app/csv_logger.py            CSV-log                     -> kommandoen positioning-csv
  app/sense_display.py         Sense HAT-visning           -> kommandoen positioning-display
  app/config.example.toml      Skabelon -> app/config.toml (passwords, stier, farver)
  systemd/*.service            Starter programmerne automatisk ved boot
  man/*.1                      Man pages                   -> man positioning-display
  tools/demo_publish.sh        Sender testdata uden ESP32'erne (make demo)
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
sudo install -d -m 755 /etc/mosquitto/certs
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
sudo chronyc clients  # viser hvem der har spurgt (gatewayen, når den kører) – kræver sudo
```

**OBS:** Pi'en har intet batteriur. Har den ikke internet, når den starter, bruger den tiden fra
sidste nedlukning, og så bliver tidsstemplerne forkerte. Sørg for internet ved opstart – eller
monter et RTC-modul, hvis systemet skal køre helt offline.

### 7. Programmernes konfiguration

```bash
cd /opt/positioning/raspberrypi/app
cp config.example.toml config.toml
nano config.toml      # indsæt passwords for logger og display (fra trin 5)
```

`username` skal være MQTT-brugerne **`logger`** og **`display`** fra trin 5 – ikke Linux-brugeren
`simoncasper`. Mosquitto har sine egne brugere.

### 8. Installér med make

Ret `User=simoncasper` i begge `.service`-filer, hvis jeres brugernavn er et andet. Derefter:

```bash
cd /opt/positioning/raspberrypi
sudo make all         # broker + NTP + kommandoer + man pages + services, og start
make status           # skal vise "active (running)" for mosquitto og begge services
```

`make help` viser alle targets:

| Target | Gør |
|---|---|
| `sudo make all` | Alt nedenfor: `broker`, `ntp`, `install`, `start` |
| `sudo make broker` | Installerer Mosquitto + vores konfiguration og ACL (`passwd` og certifikater røres ikke) |
| `sudo make ntp` | Installerer chrony som NTP-server |
| `sudo make install` | Kommandoerne i `/usr/local/bin`, man pages og systemd-services (enable) |
| `sudo make start` / `stop` / `restart` | Styrer de to services |
| `make status` | Status for broker og services |
| `sudo make uninstall` | Fjerner services, kommandoer og man pages (ikke broker, data eller config) |
| `make demo` | Sender testdata uden ESP32'erne (spørger om gateway-password) |

Efter `make install` kan programmerne startes **ved navn** fra kommandolinjen (stop først servicen,
så de ikke kæmper om LED'erne):

```bash
sudo make stop
positioning-display -t ankre      # Ctrl+C stopper: viser "Stop" og slukker LED'erne
positioning-csv -d /tmp/test
man positioning-display
sudo make start
```

Log: `journalctl -u positioning-csv -f` og `journalctl -u positioning-display -f`

**Efter `git pull`:** `sudo make install restart` (installerer evt. nye man pages/services og genstarter).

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

Tre visninger. Skift med **joystickets midterknap** (bogstavet P, A eller # vises kort), eller vælg
ved start med `-t`:

| Visning | Topic | Viser |
|---|---|---|
| `position` | `.../position` | Telefonerne i kvadratet. 8 x 8 felter á 0,5 x 0,5 m. **Grøn** = 1, **gul** = 2, **rød** = 3+ telefoner i feltet |
| `ankre` | `.../status` | Hjørnerne = A1-A4 (**grøn** = hørt inden for `anchor_ok_s`, **rød** = ikke hørt, **grå** = ukendt). Midten = gatewayen (**grøn**) |
| `antal` | `.../status` | Antal telefoner, gatewayen hører lige nu, som tal. `--` = ingen status |

- **Rødt X** (i alle visninger): ingen forbindelse til gatewayen – hverken status eller positioner i
  `status_timeout_s` sekunder (standard 90). Efter start kan X'et stå i op til 30 sekunder, indtil første
  status kommer, hvis ingen telefoner er i kvadratet.
- **Joystick op/højre/ned/venstre** drejer visningen 0/90/180/270 grader.
- En lampe i `position` slukker, når der ikke er kommet en position for telefonen i `timeout_s` sekunder.
  Gatewayen sender kun positioner for telefoner **inde** i kvadratet.
- `flip_y = true` viser anker 1 nederst til venstre.
- Status kommer kun hvert 30. sekund, så `ankre` og `antal` opdateres langsommere end `position`.

Uden Sense HAT (f.eks. på en PC) tegnes gitteret i terminalen, så programmet kan testes:
`pip install paho-mqtt` og `python3 sense_display.py`.

## Test uden ESP32'erne

```bash
cd /opt/positioning/raspberrypi
make demo        # spørger om gateway-password; stop med Ctrl+C
```

En telefon går rundt langs kanten, én står i midten, og anker 3 skifter mellem grøn og rød hvert 20. sekund.
Fra en PC (med `mosquitto-clients` og `ca.crt` fra Pi'en):

```bash
MQTT_HOST=simoncasper-pi.local MQTT_PORT=8883 MQTT_CAFILE=ca.crt ./tools/demo_publish.sh
```

Eller én enkelt position i midten:

```bash
mosquitto_pub -h localhost -u gateway -P '<gateway-password>' \
  -t elever/casper/positioning/lokale1/position \
  -m '{"id":"test","ts":"2026-12-04T10:00:00Z","x":2,"y":2,"anchors":4,"err":0.1}'
```

## Services: systemd og init.d

Begge programmer kører som **systemd-services**. De er beskrevet i `systemd/*.service`:

```ini
Requires=mosquitto.service              # uden broker ingen data; stoppes mosquitto, stoppes vi også
After=mosquitto.service network-online.target   # start først, når brokeren kører
Wants=network-online.target             # netværk er ønsket, men ikke et krav
```

`Requires=` bestemmer **afhængigheden**, `After=` bestemmer **rækkefølgen** – de to bruges sammen.
`Wants=` er en blød afhængighed: servicen starter, også selvom netværket ikke er klar.

| | **init.d** (SysV init, ældre) | **systemd** (Raspberry Pi OS i dag) |
|---|---|---|
| Beskrivelse | Et shell-script i `/etc/init.d/` med `start`, `stop`, `status` skrevet i hånden | En deklarativ unit-fil (`.service`) – man beskriver *hvad*, ikke *hvordan* |
| Rækkefølge | Nummererede links (`S20...`) i `/etc/rcN.d/`; startes én ad gangen | Afhængigheder (`Requires=`, `After=`, `Wants=`); uafhængige services startes parallelt |
| Stop | Scriptet skal selv finde processen (PID-fil) og sende signal | systemd kender processen og sender `SIGTERM` (`KillSignal=`), derefter `SIGKILL` efter `TimeoutStopSec=` |
| Genstart ved fejl | Skal programmeres selv | `Restart=on-failure` |
| Log | Hver service logger selv til en fil | Alt på stdout havner i journalen: `journalctl -u <service>` |
| Kørsel som bruger | `su`/`start-stop-daemon` i scriptet | `User=` |

Derfor er vores programmer simple: de skriver til stdout og stopper pænt på `SIGTERM` – resten
(opstart ved boot, rækkefølge, genstart, log) klarer systemd.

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
| Rødt X på displayet | Intet hørt fra gatewayen. Kører gatewayen (`MQTT: forbundet.` i dens Serial)? Kommer der data i `mosquitto_sub`? |
| Visningen `ankre` har grå hjørner, og `antal` viser `--`, men positioner virker | Ingen status modtaget. Har `display` læseret til `.../status` i ACL'en? Kør `sudo make broker` (kopierer den nye ACL). |
| Joysticket gør ingenting | Står der "Bruger Sense HAT" i loggen? Er brugeren i gruppen `input`? Kører programmet to gange (service + manuelt)? |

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
  `set_pixels`, `set_rotation`, `clear`, `show_letter`, `show_message` og evt. `stick`.
- **Ny visning**: tilføj navnet i `VIEWS` og en `..._pixels()`-metode i `Viewer` i `sense_display.py`.
