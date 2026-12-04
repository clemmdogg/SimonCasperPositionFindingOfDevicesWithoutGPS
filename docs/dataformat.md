# Dataformat (MQTT-kontrakt)

Denne fil beskriver de data, som ESP32-gatewayen sender, og som programmerne på Raspberry Pi'en læser.
Ændres formatet, skal **både** gatewayen (`src/gateway/main.cpp`) og Pi-programmerne (`raspberrypi/app/`) opdateres.

## Koordinatsystem

```
 y
 4 m  A4 ─────────────── A3
      │                  │
      │     kvadratet    │
      │                  │
 0 m  A1 ─────────────── A2
     0 m                4 m   x
```

- Enhed: meter. (0, 0) er anker 1's hjørne.
- x går fra A1 mod A2, y går fra A1 mod A4.
- Områdets størrelse står i `include/config.h` (`AREA_WIDTH_M`, `AREA_HEIGHT_M`) og i Pi'ens `config.toml`.

## Topics

Alle topics ligger under `elever/casper/positioning/lokale1/`.

| Topic | Afsender | Indhold | Hyppighed |
|---|---|---|---|
| `.../position` | Gateway | Én position for én enhed | Ca. 1 gang i sekundet pr. enhed i kvadratet |
| `.../raw` | Gateway | RSSI pr. enhed fra ét anker (til kalibrering) | 1 gang i sekundet pr. anker |
| `.../status` | Gateway | Gatewayens livstegn og tællere | Hvert 30. sekund |

## `position`

```json
{"id":"7c1e09ab","ts":"2026-12-03T10:15:03Z","x":2.41,"y":1.07,"anchors":4,"err":0.85}
```

| Felt | Type | Beskrivelse |
|---|---|---|
| `id` | tekst (8 hex-tegn) | Tilfældigt id for enheden. **Ikke** MAC-adressen. Skifter når gatewayen genstarter, ved datoskift og efter 10 min uden aktivitet. |
| `ts` | tekst | Tidspunkt i UTC, ISO 8601 (`Z` = UTC). |
| `x` | tal (m) | Position, 0 til områdets bredde. |
| `y` | tal (m) | Position, 0 til områdets højde. |
| `anchors` | heltal | Antal ankre der hørte enheden (3 eller 4). |
| `err` | tal (m) | Skønnet usikkerhed (RMS-afvigelse mellem målte og beregnede afstande). |

**Kun enheder inde i kvadratet sendes.** Positioner der vurderes at ligge udenfor, eller som er for usikre,
afvises af gatewayen (se "Filter" i `include/config.h`). Der sendes **ingen** besked når en enhed forlader
kvadratet – modtageren skal selv glemme et id, der ikke er hørt i nogle sekunder.

## `raw`

```json
{"ts":"2026-12-03T10:15:03Z","anchor":1,"seq":12,"devices":[{"id":"7c1e09ab","rssi":-61,"pk":4}]}
```

`rssi` er gennemsnitlig RSSI (dBm) over 1 sekund, `pk` er antal pakker gennemsnittet bygger på.

## `status`

Gatewayens livstegn. Vigtigste felter: `anchor_age_s` (sekunder siden hvert anker sidst blev hørt, −1 = aldrig),
`positions_sent` og `pos_rejected_*` (afviste positioner pr. filterregel).

## CSV-filer på Raspberry Pi'en

`csv_logger` gemmer hver `position`-besked som én række. Én fil pr. dag (UTC):
`positions-2026-12-03.csv`

```csv
id,ts,x,y,anchors,err
7c1e09ab,2026-12-03T10:15:03Z,2.41,1.07,4,0.85
```

Kolonnerne er de samme som felterne i JSON-beskeden. Filerne slettes automatisk efter
`retention_days` (standard 30 dage) – se `raspberrypi/app/config.toml`.

## Persondata

- Ingen MAC-adresser forlader gatewayen. Koblingen MAC → id findes kun i gatewayens RAM og slettes løbende.
- CSV-filerne indeholder derfor kun tilfældige id'er, tid og position.
- Gamle filer slettes automatisk (dataminimering).

Den fulde vurdering (hvad er persondata, risici, opbevaringstid, adgang) står i [datasikkerhed.md](datasikkerhed.md).
