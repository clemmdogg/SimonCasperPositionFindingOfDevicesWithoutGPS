#!/usr/bin/env python3
"""
csv_logger.py – Gemmer alle positioner fra MQTT i CSV-filer på Raspberry Pi'en.

  - Én fil pr. dag (UTC):  <data_dir>/positions-2026-12-03.csv
  - Kolonner:              id,ts,x,y,anchors,err   (se docs/dataformat.md)
  - Filer ældre end retention_days slettes automatisk (dataminimering).

Installeres som kommandoen "positioning-csv" (se raspberrypi/Makefile og man positioning-csv).
"""

from __future__ import annotations

import argparse
import csv
import logging
import re
import signal
from datetime import date, datetime, timedelta, timezone
from pathlib import Path

from common import (DEFAULT_CONFIG, POSITION_FIELDS, Position, __version__, connect, create_client,
                    load_config, on_valid, parse_position, setup_logging)

log = logging.getLogger("csv_logger")

FILE_PATTERN = re.compile(r"^positions-(\d{4}-\d{2}-\d{2})\.csv$")


class CsvLogger:
    def __init__(self, data_dir: Path, retention_days: int):
        self.data_dir = data_dir
        self.retention_days = retention_days
        self.last_cleanup: date | None = None
        self.data_dir.mkdir(parents=True, exist_ok=True)

    def file_for(self, day: str) -> Path:
        return self.data_dir / f"positions-{day}.csv"

    def write(self, pos: Position) -> None:
        """Tilføjer én række. Filen åbnes og lukkes hver gang, så intet går tabt ved strømsvigt."""
        path = self.file_for(pos.ts[:10])  # "2026-12-03T10:15:03Z" -> "2026-12-03"
        new_file = not path.exists()
        with path.open("a", newline="", encoding="utf-8") as f:
            writer = csv.writer(f)
            if new_file:
                writer.writerow(POSITION_FIELDS)
                log.info("Ny CSV-fil: %s", path)
            writer.writerow(pos.as_row())
        self.cleanup_if_new_day()

    def cleanup_if_new_day(self) -> None:
        today = datetime.now(timezone.utc).date()
        if self.last_cleanup != today:
            self.last_cleanup = today
            self.delete_old_files(today)

    def delete_old_files(self, today: date) -> None:
        """Sletter filer hvis dato (fra filnavnet) er ældre end retention_days."""
        oldest_allowed = today - timedelta(days=self.retention_days)
        for path in self.data_dir.glob("positions-*.csv"):
            match = FILE_PATTERN.match(path.name)
            if match and date.fromisoformat(match.group(1)) < oldest_allowed:
                path.unlink()
                log.info("Slettede gammel fil (ældre end %d dage): %s", self.retention_days, path.name)


def positive_int(text: str) -> int:
    value = int(text)
    if value < 1:
        raise argparse.ArgumentTypeError(f"skal være mindst 1, ikke {value}")
    return value


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        prog="positioning-csv",
        description="Gemmer telefonernes positioner fra MQTT i én CSV-fil pr. dag.",
        epilog="Stop med Ctrl+C (SIGINT) eller 'systemctl stop positioning-csv' (SIGTERM). Se man positioning-csv.",
    )
    parser.add_argument("-c", "--config", type=Path, default=DEFAULT_CONFIG,
                        help="sti til config.toml (standard: %(default)s)")
    parser.add_argument("-t", "--topic", help="MQTT-topic med positioner (standard: topic_position i config)")
    parser.add_argument("-d", "--data-dir", type=Path, help="mappe til CSV-filerne (standard: data_dir i config)")
    parser.add_argument("-r", "--retention", type=positive_int, metavar="DAGE",
                        help="slet filer ældre end så mange dage (standard: retention_days i config)")
    parser.add_argument("-V", "--version", action="version", version=f"%(prog)s {__version__}")
    return parser.parse_args(argv)


def main() -> None:
    args = parse_args()
    setup_logging()
    cfg = load_config(args.config)
    own = cfg["csv_logger"]
    topic = args.topic or cfg["mqtt"]["topic_position"]

    logger = CsvLogger(args.data_dir or Path(own["data_dir"]), args.retention or int(own["retention_days"]))
    logger.cleanup_if_new_day()
    log.info("Gemmer positioner fra %s i %s (sletter efter %d dage)",
             topic, logger.data_dir, logger.retention_days)

    client = create_client(cfg["mqtt"], own["username"], own["password"],
                           client_id="positioning-csv-logger",
                           handlers={topic: on_valid(parse_position, logger.write)})

    def stop(signum, _frame):
        log.info("Modtog %s - stopper", signal.Signals(signum).name)
        client.disconnect()  # får loop_forever til at returnere

    signal.signal(signal.SIGTERM, stop)  # systemctl stop / kill
    signal.signal(signal.SIGINT, stop)   # Ctrl+C

    connect(client, cfg["mqtt"])
    client.loop_forever(retry_first_connection=True)
    log.info("Stoppet")


if __name__ == "__main__":
    main()
