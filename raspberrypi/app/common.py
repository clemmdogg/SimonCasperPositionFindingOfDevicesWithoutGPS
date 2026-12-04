"""
common.py – Fælles kode for programmerne på Raspberry Pi'en.

  - Indlæser config.toml
  - Opretter MQTT-forbindelsen (virker med både paho-mqtt 1.x og 2.x)
  - Læser og validerer position- og status-beskeder (formatet er beskrevet i docs/dataformat.md)
"""

from __future__ import annotations

import json
import logging
import sys
import tomllib
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

import paho.mqtt.client as mqtt

__version__ = "1.0"

# resolve(): programmerne startes via et link i /usr/local/bin, men config.toml ligger ved siden af koden
DEFAULT_CONFIG = Path(__file__).resolve().with_name("config.toml")

# Felterne i en position-besked – og kolonnerne i CSV-filerne (samme rækkefølge)
POSITION_FIELDS = ("id", "ts", "x", "y", "anchors", "err")

log = logging.getLogger("positioning")


# ---------- Konfiguration og logging ----------

def setup_logging() -> None:
    """Logger til stdout. Under systemd havner det i journalen (journalctl -u <service>)."""
    logging.basicConfig(
        level=logging.INFO,
        format="%(asctime)s %(levelname)s %(name)s: %(message)s",
        stream=sys.stdout,
    )


def load_config(path: Path | None = None) -> dict:
    """Indlæser config.toml (standard: ved siden af programmet). Afslutter med fejl, hvis den mangler."""
    path = path or DEFAULT_CONFIG
    if not path.exists():
        sys.exit(f"Fejl: {path} findes ikke - kopier config.example.toml til config.toml og udfyld den.")
    try:
        with path.open("rb") as f:
            return tomllib.load(f)
    except tomllib.TOMLDecodeError as e:
        sys.exit(f"Fejl i {path}: {e}")


def status_topic(mqtt_cfg: dict) -> str:
    """Status-topic'et. Står det ikke i config.toml, bruges samme sti som position med /status."""
    return mqtt_cfg.get("topic_status") or mqtt_cfg["topic_position"].rsplit("/", 1)[0] + "/status"


# ---------- Position-beskeder ----------

@dataclass(frozen=True)
class Position:
    id: str
    ts: str       # UTC, ISO 8601, f.eks. "2026-12-03T10:15:03Z"
    x: float      # meter
    y: float      # meter
    anchors: int
    err: float    # meter

    def as_row(self) -> list:
        """Rækken til CSV-filen, i samme rækkefølge som POSITION_FIELDS."""
        return [self.id, self.ts, self.x, self.y, self.anchors, self.err]


def parse_position(payload: bytes) -> Position | None:
    """Læser en position-besked. Returnerer None (og logger) hvis den er ugyldig."""
    try:
        data = json.loads(payload)
        pos = Position(
            id=str(data["id"]),
            ts=str(data["ts"]),
            x=float(data["x"]),
            y=float(data["y"]),
            anchors=int(data["anchors"]),
            err=float(data["err"]),
        )
    except (ValueError, KeyError, TypeError) as e:
        log.warning("Ugyldig position-besked %r: %s", payload[:200], e)
        return None
    if len(pos.ts) < 10:
        log.warning("Position uden gyldigt tidsstempel: %r", payload[:200])
        return None
    return pos


# ---------- Status-beskeder (fra gatewayen hvert 30. sekund) ----------

@dataclass(frozen=True)
class Status:
    ts: str
    tracked: int                    # telefoner gatewayen hører lige nu
    anchor_age_s: tuple[int, ...]   # sekunder siden hvert anker sidst blev hørt (-1 = aldrig)


def parse_status(payload: bytes) -> Status | None:
    """Læser en status-besked. Returnerer None (og logger) hvis den er ugyldig."""
    try:
        data = json.loads(payload)
        return Status(
            ts=str(data.get("ts", "")),
            tracked=int(data["tracked"]),
            anchor_age_s=tuple(int(a) for a in data["anchor_age_s"]),
        )
    except (ValueError, KeyError, TypeError) as e:
        log.warning("Ugyldig status-besked %r: %s", payload[:200], e)
        return None


# ---------- MQTT ----------

Handler = Callable[[bytes], None]


def on_valid(parser: Callable[[bytes], object | None], callback: Callable) -> Handler:
    """Laver en handler, der kun kalder callback med beskeder, parser kan læse."""
    def handle(payload: bytes) -> None:
        value = parser(payload)
        if value is not None:
            callback(value)
    return handle


def create_client(mqtt_cfg: dict, username: str, password: str, client_id: str,
                  handlers: dict[str, Handler]) -> mqtt.Client:
    """
    Opretter en MQTT-klient, der abonnerer på topics i handlers og kalder handlers[topic](payload)
    for hver besked. Forbindelsen startes med connect() nedenfor.
    """
    # paho-mqtt 2.x kræver at callback-versionen angives; 1.x (Raspberry Pi OS Bookworm) kender den ikke
    if hasattr(mqtt, "CallbackAPIVersion"):
        client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=client_id)
    else:
        client = mqtt.Client(client_id=client_id)

    client.username_pw_set(username, password)
    if mqtt_cfg.get("tls", False):
        client.tls_set(ca_certs=mqtt_cfg["ca_file"])
    client.reconnect_delay_set(min_delay=1, max_delay=30)

    def on_connect(client, userdata, flags, reason_code, *args):
        # reason_code er et tal i paho 1.x og et ReasonCode-objekt i 2.x
        failed = getattr(reason_code, "is_failure", reason_code != 0)
        if failed:
            log.error("MQTT: forbindelse afvist (%s) - tjek brugernavn/password og ACL", reason_code)
            return
        log.info("MQTT: forbundet til %s:%s, abonnerer på %s",
                 mqtt_cfg["host"], mqtt_cfg["port"], ", ".join(handlers))
        for topic in handlers:  # Abonnér ved hver (gen)forbindelse
            client.subscribe(topic, qos=1)

    def on_disconnect(client, userdata, *args):
        log.warning("MQTT: forbindelsen blev afbrudt - prøver igen")

    def on_message(client, userdata, msg):
        handler = handlers.get(msg.topic)
        if handler is not None:
            handler(msg.payload)

    client.on_connect = on_connect
    client.on_disconnect = on_disconnect
    client.on_message = on_message
    return client


def connect(client: mqtt.Client, mqtt_cfg: dict) -> None:
    """Starter forbindelsen. Selve forbindelsen (og genforbindelser) sker i loop_forever/loop_start."""
    client.connect_async(mqtt_cfg["host"], int(mqtt_cfg["port"]), keepalive=60)
