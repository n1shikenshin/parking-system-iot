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