import sys
import time
import requests

API = "http://localhost:8000"


def handle_line(line):
    """Turn one protocol line from the LPC1768 into an API call."""
    line = line.strip()
    if not line:
        return

    parts = line.split(",")
    kind = parts[0]

    try:
        if kind == "SLOT" and len(parts) == 3:
            # SLOT,2,OCC
            requests.post(API + "/slot",
                          json={"slot": int(parts[1]), "state": parts[2]},
                          timeout=3)
            print("Sent slot update:", line)

        elif kind == "EVT" and len(parts) >= 2:
            sub = parts[1]
            if sub == "ENTRY" and len(parts) == 4:
                # EVT,ENTRY,4821,3
                requests.post(API + "/event",
                              json={"type": "ENTRY", "pin": parts[2],
                                    "slot": int(parts[3])},
                              timeout=3)
            elif sub == "EXIT" and len(parts) == 4:
                # EVT,EXIT,4821,2.00
                requests.post(API + "/event",
                              json={"type": "EXIT", "pin": parts[2],
                                    "fee": float(parts[3])},
                              timeout=3)
            elif sub == "ALARM":
                # EVT,ALARM
                requests.post(API + "/event", json={"type": "ALARM"}, timeout=3)
            else:
                print("Unknown EVT message:", line)
                return
            print("Sent event:", line)

        else:
            print("Ignored:", line)

    except (ValueError, requests.RequestException) as err:
        print("Error handling", repr(line), "->", err)


def run_fake():
    """Type protocol lines by hand to test without hardware."""
    print("FAKE MODE. Type protocol lines, e.g. SLOT,2,OCC  (Ctrl+C to quit)")
    while True:
        handle_line(input("> "))


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "fake":
        run_fake()
    else:
        print("Real serial mode not added yet. Run:  python bridge.py fake")