import json
import time
import urllib.request
import sqlite3
from datetime import datetime
from fastapi import FastAPI
from pydantic import BaseModel
from fastapi.responses import FileResponse

DB_PATH = "/data/parking.db"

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
    for n in range(1, 5):
        conn.execute(
            "INSERT OR IGNORE INTO slots (slot, state) VALUES (?, 'FREE')", (n,)
        )
    conn.commit()
    conn.close()


init_db()


class Event(BaseModel):
    type: str            # ENTRY, EXIT or ALARM
    pin: str | None = None
    slot: int | None = None
    fee: float | None = None


class SlotUpdate(BaseModel):
    slot: int
    state: str           # OCC or FREE


@app.get("/health")
def health():
    return {"status": "ok"}


@app.post("/event")
def add_event(e: Event):
    conn = get_db()
    conn.execute(
        "INSERT INTO events (time, type, pin, slot, fee) VALUES (?, ?, ?, ?, ?)",
        (datetime.now().isoformat(timespec="seconds"), e.type, e.pin, e.slot, e.fee),
    )
    conn.commit()
    conn.close()
    return {"saved": True}


@app.post("/slot")
def update_slot(s: SlotUpdate):
    conn = get_db()
    conn.execute("UPDATE slots SET state = ? WHERE slot = ?", (s.state, s.slot))
    conn.commit()
    conn.close()
    return {"saved": True}


@app.get("/events")
def list_events():
    conn = get_db()
    rows = conn.execute("SELECT * FROM events ORDER BY id DESC LIMIT 50").fetchall()
    conn.close()
    return [dict(r) for r in rows]


@app.get("/slots")
def list_slots():
    conn = get_db()
    rows = conn.execute("SELECT * FROM slots ORDER BY slot").fetchall()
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
    # cache for 10 minutes so we don't call the API on every dashboard refresh
    if time.time() - _weather_cache["time"] > 600 or _weather_cache["data"] is None:
        try:
            with urllib.request.urlopen(WEATHER_URL, timeout=5) as r:
                cur = json.load(r)["current"]
            raining = cur["precipitation"] > 0
            rate = round(BASE_RATE * (1 - RAIN_DISCOUNT) if raining else BASE_RATE, 2)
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