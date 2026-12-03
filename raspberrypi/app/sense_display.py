#!/usr/bin/env python3
"""
sense_display.py – Viser telefonernes positioner på Sense HAT'ens 8x8 LED-matrix.

  - Kvadratet (f.eks. 4 x 4 m) deles i 8 x 8 felter (0,5 x 0,5 m pr. lampe).
  - Hver telefon tænder lampen i sit felt. Farven viser hvor mange telefoner der er i feltet.
  - En lampe slukkes, når der ikke er kommet en position for id'et i timeout_s sekunder
    (gatewayen sender ingen besked, når en telefon forlader kvadratet).

Uden Sense HAT (f.eks. på en PC) bruges Sense HAT-emulatoren, hvis den er installeret,
ellers tegnes gitteret i terminalen.

Kør:  python3 sense_display.py [sti/til/config.toml]
"""

from __future__ import annotations

import logging
import signal
import threading
import time
from dataclasses import dataclass

from common import Position, connect, create_client, load_config, setup_logging

log = logging.getLogger("sense_display")

GRID = 8
OFF = (0, 0, 0)


@dataclass
class Seen:
    col: int
    row: int
    last_seen: float  # time.monotonic()


def position_to_cell(x: float, y: float, width: float, height: float) -> tuple[int, int]:
    """Meter -> felt (kolonne, række) i 0..7. Række 0 er ved y = 0 (anker 1's side)."""
    col = int(x / (width / GRID))
    row = int(y / (height / GRID))
    return min(max(col, 0), GRID - 1), min(max(row, 0), GRID - 1)


# ---------- Display-backends (Sense HAT, emulator eller terminal) ----------

class ConsoleDisplay:
    """Tegner gitteret i terminalen – til test uden Sense HAT."""

    def __init__(self):
        self.last = None

    def set_rotation(self, rotation: int) -> None:
        pass

    def set_pixels(self, pixels: list) -> None:
        if pixels == self.last:
            return
        self.last = pixels
        lines = []
        for r in range(GRID):
            row = pixels[r * GRID:(r + 1) * GRID]
            lines.append(" ".join("#" if p != OFF else "." for p in row))
        print("\n".join(lines) + "\n", flush=True)

    def clear(self) -> None:
        self.set_pixels([OFF] * GRID * GRID)


def open_display():
    try:
        from sense_hat import SenseHat
        log.info("Bruger Sense HAT")
        return SenseHat()
    except (ImportError, OSError) as e:
        log.warning("Sense HAT ikke tilgængelig (%s)", e)
    try:
        from sense_emu import SenseHat
        log.info("Bruger Sense HAT-emulatoren")
        return SenseHat()
    except ImportError:
        log.info("Tegner i terminalen i stedet")
        return ConsoleDisplay()


# ---------- Visning ----------

class GridDisplay:
    def __init__(self, cfg: dict):
        self.width = float(cfg["area_width_m"])
        self.height = float(cfg["area_height_m"])
        self.timeout = float(cfg["timeout_s"])
        self.flip_y = bool(cfg["flip_y"])
        self.colors = [tuple(cfg["color_one"]), tuple(cfg["color_two"]), tuple(cfg["color_many"])]

        self.devices: dict[str, Seen] = {}
        self.lock = threading.Lock()  # on_position kører i MQTT-tråden, render i hovedtråden

        self.display = open_display()
        self.display.set_rotation(int(cfg["rotation"]))
        self.display.clear()

    def on_position(self, pos: Position) -> None:
        col, row = position_to_cell(pos.x, pos.y, self.width, self.height)
        with self.lock:
            self.devices[pos.id] = Seen(col, row, time.monotonic())

    def render(self) -> None:
        now = time.monotonic()
        counts = [[0] * GRID for _ in range(GRID)]
        with self.lock:
            # Glem telefoner der ikke er hørt i timeout_s (har forladt kvadratet)
            for dev_id in [i for i, s in self.devices.items() if now - s.last_seen > self.timeout]:
                del self.devices[dev_id]
            for s in self.devices.values():
                counts[s.row][s.col] += 1

        pixels = []
        for led_row in range(GRID):
            # LED-række 0 er øverst. Med flip_y vises y = 0 (anker 1) nederst.
            row = GRID - 1 - led_row if self.flip_y else led_row
            for col in range(GRID):
                n = counts[row][col]
                pixels.append(OFF if n == 0 else self.colors[min(n, 3) - 1])
        self.display.set_pixels(pixels)

    def clear(self) -> None:
        self.display.clear()


def main() -> None:
    setup_logging()
    cfg = load_config()
    own = cfg["display"]

    grid = GridDisplay(own)
    client = create_client(cfg["mqtt"], own["username"], own["password"],
                           client_id="positioning-sense-display", on_position=grid.on_position)
    connect(client, cfg["mqtt"])
    client.loop_start()  # MQTT i baggrundstråd, LED-opdatering i hovedtråden

    running = True

    def stop(*_):
        nonlocal running
        running = False

    signal.signal(signal.SIGTERM, stop)  # systemctl stop
    signal.signal(signal.SIGINT, stop)   # Ctrl+C

    refresh = float(own["refresh_s"])
    try:
        while running:
            grid.render()
            time.sleep(refresh)
    finally:
        client.loop_stop()
        grid.clear()  # Sluk alle lamper ved stop
        log.info("Stoppet")


if __name__ == "__main__":
    main()
