#!/usr/bin/env python3
"""
csv_logger.py – Gemmer alle positioner fra MQTT i CSV-filer på Raspberry Pi'en.

  - Én fil pr. dag (UTC):  <data_dir>/positions-2026-12-03.csv
  - Kolonner:              id,ts,x,y,anchors,err   (se docs/dataformat.md)
  - Filer ældre end retention_days slettes automatisk (dataminimering).

Kør:  python3 csv_logger.py [sti/til/config.toml]
"""

from __future__ import annotations

import csv
import logging
import re
from datetime import date, datetime, timedelta, timezone
from pathlib import Path

from common import POSITION_FIELDS, Position, connect, create_client, load_config, setup_logging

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


def main() -> None:
    setup_logging()
    cfg = load_config()
    own = cfg["csv_logger"]

    logger = CsvLogger(Path(own["data_dir"]), int(own["retention_days"]))
    logger.cleanup_if_new_day()
    log.info("Gemmer positioner i %s (sletter efter %d dage)", logger.data_dir, logger.retention_days)

    client = create_client(cfg["mqtt"], own["username"], own["password"],
                           client_id="positioning-csv-logger", on_position=logger.write)
    connect(client, cfg["mqtt"])
    client.loop_forever(retry_first_connection=True)


if __name__ == "__main__":
    main()
