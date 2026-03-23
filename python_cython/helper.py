from __future__ import annotations

from datetime import datetime


def current_time() -> str:
    """Текущее локальное время (ISO 8601)."""
    return datetime.now().isoformat(timespec="seconds")
