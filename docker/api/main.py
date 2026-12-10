
import json
import time
import urllib.request
import sqlite3
from datetime import datetime, timedelta, timezone
from fastapi import FastAPI
from pydantic import BaseModel
from fastapi.responses import FileResponse
import holidays as pyholidays

DB_PATH = "/data/parking.db"
MY_TZ = timezone(timedelta(hours=8))  # Malaysia time

app = FastAPI()


def get_db():
    conn = sqlite3.connect(DB_PATH)
    conn.row_factory = sqlite3.Row
    return conn


def init_db():
    conn = get_db()
    conn.execute("""
        CREATE TABLE IF NOT EXISTS events (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            time TEXT NOT NULL,
            type TEXT NOT NULL,
            pin TEXT,
            slot INTEGER,
            fee REAL
        )
    """)
    conn.execute("""
        CREATE TABLE IF NOT EXISTS slots (
            slot INTEGER PRIMARY KEY,
            state TEXT NOT NULL
        )
    """)

    # EDIT A: Add pin column if it does not already exist
    try:
        conn.execute("ALTER TABLE slots ADD COLUMN pin TEXT")
    except sqlite3.OperationalError:
        pass  # column already exists

    for n in range(1, 5):
        conn.execute(
            "INSERT OR IGNORE INTO slots (slot, state) VALUES (?, 'FREE')", (n,)
        )

    conn.commit()
    conn.close()


init_db()


class Event(BaseModel):
    type: str  # ENTRY, EXIT or ALARM
    pin: str | None = None
    slot: int | None = None
    fee: float | None = None


# EDIT B: Updated SlotUpdate class
class SlotUpdate(BaseModel):
    slot: int
    state: str  # OCC or FREE
    pin: str | None = None


@app.get("/health")
def health():
    return {"status": "ok"}


@app.post("/event")
def add_event(e: Event):
    conn = get_db()
    conn.execute(
        "INSERT INTO events (time, type, pin, slot, fee) VALUES (?, ?, ?, ?, ?)",
        (
            datetime.now(MY_TZ).isoformat(timespec="seconds"),
            e.type,
            e.pin,
            e.slot,
            e.fee,
        ),
    )
    conn.commit()
    conn.close()
    return {"saved": True}


# EDIT C: Updated update_slot function
@app.post("/slot")
def update_slot(s: SlotUpdate):
    conn = get_db()
    conn.execute(
        "UPDATE slots SET state = ?, pin = ? WHERE slot = ?",
        (s.state, s.pin if s.state == "OCC" else None, s.slot),
    )
    conn.commit()
    conn.close()
    return {"saved": True}


@app.get("/events")
def list_events():
    conn = get_db()
    rows = conn.execute(
        "SELECT * FROM events ORDER BY id DESC LIMIT 50"
    ).fetchall()
    conn.close()
    return [dict(r) for r in rows]


@app.get("/slots")
def list_slots():
    conn = get_db()
    rows = conn.execute(
        "SELECT * FROM slots ORDER BY slot"
    ).fetchall()
    conn.close()
    return [dict(r) for r in rows]


@app.get("/")
def dashboard():
    return FileResponse("static/index.html")


# ---------- external data: live weather (Open-Meteo, no API key) ----------
WEATHER_URL = (
    "https://api.open-meteo.com/v1/forecast"
    "?latitude=4.5975&longitude=101.0901"
    "&current=temperature_2m,precipitation"
)

BASE_RATE = 0.50          # RM per simulated minute
RAIN_DISCOUNT = 0.20      # 20% off while it is raining

_weather_cache = {"time": 0, "data": None}


@app.get("/weather")
def weather():
    # Cache for 10 minutes
    if time.time() - _weather_cache["time"] > 600 or _weather_cache["data"] is None:
        try:
            with urllib.request.urlopen(WEATHER_URL, timeout=5) as r:
                cur = json.load(r)["current"]

            raining = cur["precipitation"] > 0
            rate = round(
                BASE_RATE * (1 - RAIN_DISCOUNT) if raining else BASE_RATE, 2
            )

            _weather_cache["data"] = {
                "city": "Ipoh",
                "temperature": cur["temperature_2m"],
                "precipitation": cur["precipitation"],
                "raining": raining,
                "rate": rate,
            }
            _weather_cache["time"] = time.time()

        except Exception as err:
            return {"error": str(err)}

    return _weather_cache["data"]


# ---------- external data: public holidays ----------
_holiday_cache = {}


def get_holidays(year):
    """Return {date: name} for Malaysian public holidays."""
    if year not in _holiday_cache:
        _holiday_cache[year] = {
            d.strftime("%Y-%m-%d"): name
            for d, name in pyholidays.country_holidays("MY", years=year).items()
        }
    return _holiday_cache[year]


@app.get("/holiday")
def holiday(date: str | None = None):
    # ?date=2026-12-25 lets you test a holiday
    key = date or datetime.now(MY_TZ).strftime("%Y-%m-%d")

    try:
        days = get_holidays(int(key[:4]))
    except Exception as err:
        return {"error": str(err)}

    year = int(key[:4])
    all_days = {
        **get_holidays(year),
        **get_holidays(year + 1)
    }

    upcoming = [
        {"date": d, "name": n}
        for d, n in sorted(all_days.items())
        if d > key
    ][:3]

    return {
        "date": key,
        "is_holiday": key in days,
        "name": days.get(key),
        "upcoming": upcoming,
    }


@app.get("/pricing")
def pricing(date: str | None = None):
    h = holiday(date)
    w = weather()
    rate, reason = BASE_RATE, "Standard rate"

    if "error" not in w and w["raining"]:
        rate, reason = w["rate"], "Rain discount (20%)"

    if "error" not in h and h["is_holiday"]:
        rate, reason = 0.0, "Public holiday: " + h["name"] + " (free)"

    return {
        "rate": rate,
        "reason": reason,
        "holiday": h,
        "weather": w,
    }


# ---------- statistics for the dashboard ----------
@app.get("/stats")
def stats():
    conn = get_db()

    totals = conn.execute("""
        SELECT
            COALESCE(SUM(CASE WHEN type = 'EXIT' THEN fee END), 0) AS revenue,
            SUM(type = 'ENTRY') AS entries,
            SUM(type = 'EXIT') AS exits,
            SUM(type = 'ALARM') AS alarms
        FROM events
    """).fetchone()

    rows = conn.execute("""
        SELECT substr(time, 12, 2) AS hour, COUNT(*) AS n
        FROM events
        WHERE type = 'ENTRY'
        GROUP BY hour
    """).fetchall()

    conn.close()

    by_hour = [0] * 24
    for r in rows:
        by_hour[int(r["hour"])] = r["n"]

    return {
        "revenue": round(totals["revenue"], 2),
        "entries": totals["entries"] or 0,
        "exits": totals["exits"] or 0,
        "alarms": totals["alarms"] or 0,
        "by_hour": by_hour,
    }
