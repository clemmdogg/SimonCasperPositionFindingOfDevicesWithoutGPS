#!/usr/bin/env python3
"""
sense_display.py – Viser data fra positioneringssystemet på Sense HAT'ens 8x8 LED-matrix.

Tre visninger (skift med joystickets midterknap, vælg start-visning med -t):

  position  Topic .../position. Kvadratet (f.eks. 4 x 4 m) deles i 8 x 8 felter (0,5 m pr. lampe).
            Hver telefon tænder lampen i sit felt. Farven viser antal telefoner i feltet.
            En lampe slukkes, når der ikke er kommet en position for id'et i timeout_s sekunder.
  ankre     Topic .../status. De fire hjørner er ankrene (grøn = hørt for nylig, rød = ikke hørt).
            Midten er gatewayen (grøn = gatewayen sender data).
  antal     Topic .../status. Antal telefoner, gatewayen hører lige nu, vist som tal.

Rødt X (i alle visninger): ingen forbindelse til gatewayen - hverken status eller positioner
modtaget i status_timeout_s sekunder (eller endnu ikke modtaget siden start).

Joystick: midterknap = næste visning. Op/højre/ned/venstre = drej visningen 0/90/180/270 grader.
Stop (Ctrl+C eller systemctl stop): viser "Stop" og slukker LED'erne.

Uden Sense HAT (f.eks. på en PC) bruges Sense HAT-emulatoren, hvis den er installeret,
ellers tegnes gitteret i terminalen (uden joystick).

Installeres som kommandoen "positioning-display" (se raspberrypi/Makefile og man positioning-display).
"""

from __future__ import annotations

import argparse
import logging
import signal
import threading
import time
from dataclasses import dataclass
from pathlib import Path

from common import (DEFAULT_CONFIG, Position, Status, __version__, connect, create_client, load_config,
                    on_valid, parse_position, parse_status, setup_logging, status_topic)

log = logging.getLogger("sense_display")

GRID = 8
OFF = (0, 0, 0)
GREEN = (0, 180, 0)
RED = (200, 0, 0)
GREY = (40, 40, 40)
WHITE = (180, 180, 180)

VIEWS = ("position", "ankre", "antal")
VIEW_LETTER = {"position": "P", "ankre": "A", "antal": "#"}  # vises kort ved skift af visning
ROTATIONS = (0, 90, 180, 270)
STICK_ROTATION = {"up": 0, "right": 90, "down": 180, "left": 270}

# Hjørnet (kolonne, række) for anker 1-4 i "verdens-gitteret", hvor række 0 er y = 0.
# Passer med placeringen i include/config.h:  A4 (0,H)  A3 (W,H)
#                                             A1 (0,0)  A2 (W,0)
ANCHOR_CORNERS = ((0, 0), (6, 0), (6, 6), (0, 6))  # øverste venstre felt i hver 2x2-blok
GATEWAY_BLOCK = (3, 3)                              # 2x2-blok i midten

# Rødt X over hele displayet: ingen forbindelse til gatewayen
NO_GATEWAY = [RED if col == row or col == GRID - 1 - row else OFF
              for row in range(GRID) for col in range(GRID)]

# Tal i 3x5 pixels til visningen "antal"
FONT = {
    "0": ("111", "101", "101", "101", "111"),
    "1": ("010", "110", "010", "010", "111"),
    "2": ("111", "001", "111", "100", "111"),
    "3": ("111", "001", "111", "001", "111"),
    "4": ("101", "101", "111", "001", "001"),
    "5": ("111", "100", "111", "001", "111"),
    "6": ("111", "100", "111", "101", "111"),
    "7": ("111", "001", "010", "010", "010"),
    "8": ("111", "101", "111", "101", "111"),
    "9": ("111", "101", "111", "001", "111"),
    "-": ("000", "000", "111", "000", "000"),
}


# ---------- Rene funktioner (kan testes uden Sense HAT) ----------

def position_to_cell(x: float, y: float, width: float, height: float) -> tuple[int, int]:
    """Meter -> felt (kolonne, række) i 0..7. Række 0 er ved y = 0 (anker 1's side)."""
    col = int(x / (width / GRID))
    row = int(y / (height / GRID))
    return min(max(col, 0), GRID - 1), min(max(row, 0), GRID - 1)


def blank() -> list[list[tuple]]:
    return [[OFF] * GRID for _ in range(GRID)]


def to_pixels(world: list[list[tuple]], flip_y: bool) -> list[tuple]:
    """Verdens-gitter (række 0 = y = 0) -> 64 pixels til set_pixels (LED-række 0 er øverst)."""
    pixels = []
    for led_row in range(GRID):
        row = GRID - 1 - led_row if flip_y else led_row
        pixels.extend(world[row])
    return pixels


def fill_block(world: list[list[tuple]], col: int, row: int, colour: tuple, size: int = 2) -> None:
    for r in range(row, row + size):
        for c in range(col, col + size):
            world[r][c] = colour


def number_pixels(value: int | None, colour: tuple) -> list[tuple]:
    """Tal 0-99 med 3x5-skrift, centreret. None vises som "--". Over 99 vises som 99."""
    text = "--" if value is None else str(min(max(value, 0), 99))
    width = len(text) * 4 - 1
    left, top = (GRID - width) // 2, (GRID - 5) // 2
    pixels = [OFF] * (GRID * GRID)
    for i, char in enumerate(text):
        for r, line in enumerate(FONT[char]):
            for c, bit in enumerate(line):
                if bit == "1":
                    pixels[(top + r) * GRID + left + i * 4 + c] = colour
    return pixels


# ---------- Display-backends (Sense HAT, emulator eller terminal) ----------

class ConsoleDisplay:
    """Tegner gitteret i terminalen – til test uden Sense HAT. Har intet joystick."""

    stick = None

    def __init__(self):
        self.last = None

    def set_rotation(self, rotation: int, redraw: bool = True) -> None:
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

    def show_letter(self, letter: str, text_colour=WHITE) -> None:
        print(f"[{letter}]", flush=True)
        self.last = None

    def show_message(self, text: str, scroll_speed: float = 0.1, text_colour=WHITE) -> None:
        print(f">>> {text}", flush=True)

    def clear(self) -> None:
        self.set_pixels([OFF] * GRID * GRID)


def open_display():
    try:
        from sense_hat import SenseHat
        display = SenseHat()
        log.info("Bruger Sense HAT")
        return display
    except (ImportError, OSError) as e:
        log.warning("Sense HAT ikke tilgængelig (%s)", e)
    try:
        from sense_emu import SenseHat
        display = SenseHat()
        log.info("Bruger Sense HAT-emulatoren")
        return display
    except ImportError:
        log.info("Tegner i terminalen i stedet (uden joystick)")
        return ConsoleDisplay()


# ---------- Visning ----------

@dataclass
class Seen:
    col: int
    row: int
    last_seen: float  # time.monotonic()


class Viewer:
    def __init__(self, cfg: dict, display, view: str, rotation: int, timeout: float):
        self.width = float(cfg["area_width_m"])
        self.height = float(cfg["area_height_m"])
        self.timeout = timeout
        self.flip_y = bool(cfg.get("flip_y", True))
        self.colors = [tuple(cfg["color_one"]), tuple(cfg["color_two"]), tuple(cfg["color_many"])]
        self.anchor_ok_s = float(cfg.get("anchor_ok_s", 10))
        self.status_timeout_s = float(cfg.get("status_timeout_s", 90))

        self.devices: dict[str, Seen] = {}
        self.status: Status | None = None
        self.status_time = 0.0
        self.gateway_time: float | None = None  # sidst hørt fra gatewayen (status eller position)
        self.gateway_alive: bool | None = None  # til log, når forbindelsen skifter
        self.lock = threading.Lock()  # on_position/on_status kører i MQTT-tråden, render i hovedtråden

        self.view = view
        self.rotation = rotation
        self.pause_until = 0.0  # visningens bogstav står på LED'erne indtil da

        self.display = display
        self.display.set_rotation(rotation)
        self.display.clear()

    # --- data fra MQTT ---
    def on_position(self, pos: Position) -> None:
        col, row = position_to_cell(pos.x, pos.y, self.width, self.height)
        with self.lock:
            now = time.monotonic()
            self.devices[pos.id] = Seen(col, row, now)
            self.gateway_time = now

    def on_status(self, status: Status) -> None:
        with self.lock:
            self.status = status
            self.status_time = time.monotonic()
            self.gateway_time = self.status_time

    # --- joystick ---
    def handle_stick(self) -> None:
        stick = getattr(self.display, "stick", None)
        if stick is None:
            return
        for event in stick.get_events():
            if event.action != "pressed":
                continue
            if event.direction == "middle":
                self.next_view()
            elif event.direction in STICK_ROTATION:
                self.set_rotation(STICK_ROTATION[event.direction])

    def next_view(self) -> None:
        self.view = VIEWS[(VIEWS.index(self.view) + 1) % len(VIEWS)]
        log.info("Visning: %s", self.view)
        self.display.show_letter(VIEW_LETTER[self.view], text_colour=WHITE)
        self.pause_until = time.monotonic() + 0.7

    def set_rotation(self, rotation: int) -> None:
        if rotation != self.rotation:
            self.rotation = rotation
            self.display.set_rotation(rotation)
            log.info("Rotation: %d grader", rotation)

    # --- tegning ---
    def render(self) -> None:
        now = time.monotonic()
        if now < self.pause_until:
            return
        if not self.check_gateway(now):
            self.display.set_pixels(NO_GATEWAY)
            return
        if self.view == "position":
            pixels = self.position_pixels(now)
        elif self.view == "ankre":
            pixels = self.anchor_pixels(now)
        else:
            pixels = self.count_pixels(now)
        self.display.set_pixels(pixels)

    def check_gateway(self, now: float) -> bool:
        """True hvis gatewayen er hørt inden for status_timeout_s. Logger, når det skifter."""
        with self.lock:
            alive = self.gateway_time is not None and now - self.gateway_time <= self.status_timeout_s
        if alive != self.gateway_alive:
            self.gateway_alive = alive
            if alive:
                log.info("Forbindelse til gatewayen")
            elif self.gateway_time is None:
                log.warning("Ingen forbindelse til gatewayen endnu - viser rødt X")
            else:
                log.warning("Ingen forbindelse til gatewayen (intet hørt i %.0f s) - viser rødt X",
                            self.status_timeout_s)
        return alive

    def position_pixels(self, now: float) -> list[tuple]:
        counts = [[0] * GRID for _ in range(GRID)]
        with self.lock:
            # Glem telefoner der ikke er hørt i timeout sekunder (har forladt kvadratet)
            for dev_id in [i for i, s in self.devices.items() if now - s.last_seen > self.timeout]:
                del self.devices[dev_id]
            for s in self.devices.values():
                counts[s.row][s.col] += 1
        world = [[OFF if n == 0 else self.colors[min(n, 3) - 1] for n in row] for row in counts]
        return to_pixels(world, self.flip_y)

    def fresh_status(self, now: float) -> Status | None:
        with self.lock:
            if self.status is None or now - self.status_time > self.status_timeout_s:
                return None
            return self.status

    def anchor_pixels(self, now: float) -> list[tuple]:
        status = self.fresh_status(now)
        world = blank()
        fill_block(world, *GATEWAY_BLOCK, GREEN)  # vises kun, når gatewayen er hørt (ellers rødt X)
        for i, (col, row) in enumerate(ANCHOR_CORNERS):
            if status is None or i >= len(status.anchor_age_s):
                colour = GREY  # ukendt
            else:
                age = status.anchor_age_s[i]
                colour = GREEN if 0 <= age <= self.anchor_ok_s else RED
            fill_block(world, col, row, colour)
        return to_pixels(world, self.flip_y)

    def count_pixels(self, now: float) -> list[tuple]:
        status = self.fresh_status(now)
        return number_pixels(status.tracked if status else None, WHITE)

    def goodbye(self) -> None:
        """Viser at programmet stopper, og slukker derefter LED'erne."""
        self.display.show_message("Stop", scroll_speed=0.05, text_colour=RED)
        self.display.clear()


# ---------- Kommandolinje ----------

def positive_float(text: str) -> float:
    value = float(text)
    if value <= 0:
        raise argparse.ArgumentTypeError(f"skal være større end 0, ikke {text}")
    return value


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        prog="positioning-display",
        description="Viser telefonernes positioner, ankerstatus eller antal telefoner på Sense HAT'en.",
        epilog="Joystick: midterknap skifter visning, retningerne drejer visningen. "
               "Stop med Ctrl+C eller 'systemctl stop positioning-display'. Se man positioning-display.",
    )
    parser.add_argument("-t", "--view", choices=VIEWS,
                        help="visning (og dermed topic) at starte med: position = .../position, "
                             "ankre og antal = .../status (standard: view i config, ellers position)")
    parser.add_argument("-c", "--config", type=Path, default=DEFAULT_CONFIG,
                        help="sti til config.toml (standard: %(default)s)")
    parser.add_argument("-r", "--rotation", type=int, choices=ROTATIONS,
                        help="drej visningen 0, 90, 180 eller 270 grader (standard: rotation i config)")
    parser.add_argument("--timeout", type=positive_float, metavar="SEK",
                        help="sluk en telefons lampe efter så mange sekunder uden position "
                             "(standard: timeout_s i config)")
    parser.add_argument("-V", "--version", action="version", version=f"%(prog)s {__version__}")
    return parser.parse_args(argv)


def main() -> None:
    args = parse_args()
    setup_logging()
    cfg = load_config(args.config)
    own = cfg["display"]

    view = args.view or own.get("view", "position")
    if view not in VIEWS:
        raise SystemExit(f"Fejl: view = \"{view}\" i config.toml - skal være en af {', '.join(VIEWS)}")
    rotation = args.rotation if args.rotation is not None else int(own.get("rotation", 0))
    timeout = args.timeout or float(own.get("timeout_s", 5))

    running = True

    def stop(signum, _frame):
        nonlocal running
        log.info("Modtog %s - stopper", signal.Signals(signum).name)
        running = False

    signal.signal(signal.SIGTERM, stop)  # systemctl stop / kill
    signal.signal(signal.SIGINT, stop)   # Ctrl+C

    viewer = Viewer(own, open_display(), view, rotation, timeout)
    log.info("Visning: %s, rotation %d grader", view, rotation)

    client = create_client(cfg["mqtt"], own["username"], own["password"],
                           client_id="positioning-sense-display",
                           handlers={
                               cfg["mqtt"]["topic_position"]: on_valid(parse_position, viewer.on_position),
                               status_topic(cfg["mqtt"]): on_valid(parse_status, viewer.on_status),
                           })
    connect(client, cfg["mqtt"])
    client.loop_start()  # MQTT i baggrundstråd, LED'er og joystick i hovedtråden

    refresh = float(own.get("refresh_s", 0.2))
    try:
        while running:
            viewer.handle_stick()
            viewer.render()
            time.sleep(refresh)
    finally:
        client.disconnect()
        client.loop_stop()
        viewer.goodbye()
        log.info("Stoppet")


if __name__ == "__main__":
    main()
