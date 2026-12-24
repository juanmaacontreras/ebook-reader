"""Is there still a reason to run? The Linux service lives only as long as Atril is open on this PC
or something is left to narrate (User decisions, 2026-12-24). Stdlib only."""

from __future__ import annotations

import time
from pathlib import Path


def app_open(proc: Path = Path("/proc")) -> bool:
    """Is Atril open on this PC? Only its desktop app can ask for a narration."""
    for comm in proc.glob("[0-9]*/comm"):
        try:
            if comm.read_text().strip() == "atril":
                return True
        except OSError:
            pass  # that process just ended
    return False


class Visit:
    """The margin covers the app closing and opening again to update itself."""

    def __init__(self, margin: float = 120, is_open=app_open, clock=time.time) -> None:
        self.margin, self.is_open, self.clock = margin, is_open, clock
        self.seen = clock()

    def over(self) -> bool:
        """Ask only when nothing is left to narrate. The app's launcher starts the service next time."""
        if self.is_open():
            self.seen = self.clock()
        return self.clock() - self.seen > self.margin
