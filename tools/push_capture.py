"""Capture HA's pushes to the display, the device's reports and Z2M's log about them, with wall-clock times.

For real wakes (no serial log): how long each wake's view took to land (docs/research/wake-delivery-bench.md).

Capture:  python push_capture.py [MINUTES]        (default 15; Ctrl+C stops earlier)
Summary:  python push_capture.py --summary [LOG]  (default: the newest capture log)

Env: MQTT_HOST (default 192.168.0.32), MQTT_PORT (1883), MQTT_USER, MQTT_PASS.
Writes push_capture_<date>_<time>.log to LOG_DIR (default %TEMP%/gl_test) and echoes every line:
  HA   a push HA published (zigbee2mqtt/<device>/set)
  DEV  a state message Z2M published for the device (one per report it received)
  Z2M  a Z2M log line about the device, or any warning or error. Z2M sends its log to MQTT only from info up,
       unless advanced.log_debug_to_mqtt_frontend is on; the debug lines are in its log file.
"""
import datetime
import glob
import json
import os
import re
import sys
import time

DEVICE = "gf_lobby_greenlight"
DEVICE_IEEE = "0x10bda3fffea02724"
KEYWORDS = ("NWK_TABLE_FULL", "extRouteDisc", "Node relation", "MAC_", "NWK_", "Delivery failed", "Timeout")
LOG_DIR = os.environ.get("LOG_DIR", os.path.join(os.environ.get("TEMP", "."), "gl_test"))
# Device reports that come at about the same time after the wake push in most wakes, answer or not: the wake's own
# reports (WAKE_REPORTS_DELAY_MS after the wake counter) and one more about 3.5 s after the push.
WAKE_REPORTS_S = ((1.5, 2.5), (3.3, 3.9))
STALL_S = 5.0  # no answer this long after the push: the push was lost, and Z2M's recovery (about 6 s) delivered it


def capture(minutes):
    import paho.mqtt.client as mqtt

    os.makedirs(LOG_DIR, exist_ok=True)
    path = os.path.join(LOG_DIR, datetime.datetime.now().strftime("push_capture_%Y%m%d_%H%M%S.log"))
    out = open(path, "a", encoding="utf-8")

    def emit(kind, text):
        line = f"{datetime.datetime.now().strftime('%H:%M:%S.%f')[:-3]} {kind:5} {text}"
        print(line, flush=True)
        out.write(line + "\n")
        out.flush()

    def on_connect(client, userdata, flags, reason, properties):
        emit("info", f"connected ({reason}), logging to {path}")
        client.subscribe([("zigbee2mqtt/bridge/logging", 0), (f"zigbee2mqtt/{DEVICE}", 0),
                          (f"zigbee2mqtt/{DEVICE}/set", 0)])

    def on_message(client, userdata, msg):
        payload = msg.payload.decode("utf-8", "replace")
        if msg.topic.endswith("/set"):
            emit("HA", payload)
        elif msg.topic == f"zigbee2mqtt/{DEVICE}":
            try:
                state = json.loads(payload)
                keys = ("wake_count", "awake", "shown_view_id", "dataset_hash", "occupancy", "linkquality",
                        "last_seen")
                emit("DEV", " ".join(f"{k}={state[k]}" for k in keys if k in state))
            except ValueError:
                emit("DEV", payload)
        else:
            try:
                entry = json.loads(payload)
                level, message = entry.get("level", "?"), entry.get("message", "")
            except ValueError:
                level, message = "?", payload
            if f"topic 'zigbee2mqtt/{DEVICE}'" in message:
                return  # the device state publish, already logged from its own topic
            about_device = DEVICE in message or DEVICE_IEEE in message
            if about_device or level in ("warning", "warn", "error") or any(k in message for k in KEYWORDS):
                emit("Z2M", f"[{level}] {message}")

    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
    if os.environ.get("MQTT_USER"):
        client.username_pw_set(os.environ["MQTT_USER"], os.environ.get("MQTT_PASS"))
    client.on_connect = on_connect
    client.on_message = on_message
    client.connect(os.environ.get("MQTT_HOST", "192.168.0.32"), int(os.environ.get("MQTT_PORT", "1883")))
    client.loop_start()
    try:
        time.sleep(minutes * 60)
    except KeyboardInterrupt:
        pass
    client.loop_stop()
    emit("info", "stopped")


def summary(path):
    """One line per wake: when the first view landed after the wake push (the first device report after it that
    is not one of the wake's own reports), how many pushes HA sent, and Z2M's errors. Z2M sends the device one
    request at a time, so after a lost push HA's later pushes are not answered either until Z2M's recovery: a
    stall shows as no answer for about 6 s. A view that really lands inside a WAKE_REPORTS_S window is counted
    late; check doubtful wakes in the log."""
    stamp = lambda s: datetime.datetime.strptime(s, "%H:%M:%S.%f")
    wakes, last = [], None
    for line in open(path, encoding="utf-8"):
        kind = line[13:18].strip()
        m = re.search(r"wake_count=(\d+)", line)
        if kind == "DEV" and m and int(m.group(1)) != last:
            last = int(m.group(1))
            wakes.append({"count": last, "t": stamp(line[:12]), "pushes": [], "reports": [], "errors": []})
        elif wakes:
            wake = wakes[-1]
            if kind == "HA":
                wake["pushes"].append(stamp(line[:12]))
            elif kind == "DEV":
                wake["reports"].append(stamp(line[:12]))
            elif "[error]" in line:
                wake["errors"].append(line[13:].strip())
    print(f"{path}\n")
    for wake in wakes:
        if not wake["pushes"]:
            continue  # a stale state message, not a wake
        push = wake["pushes"][0]
        landed = [s for s in ((r - push).total_seconds() for r in wake["reports"] if r > push)
                  if not any(low <= s <= high for low, high in WAKE_REPORTS_S)]
        verdict = f"view after {landed[0]:5.2f} s" if landed else "no view seen"
        if not landed or landed[0] > STALL_S:
            verdict += "  STALL"
        print(f"wake {wake['count']} {wake['t'].strftime('%H:%M:%S')}  {verdict}  ({len(wake['pushes'])} pushes)")
        for error in wake["errors"]:
            print(f"    {error[:160]}")


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "--summary":
        logs = sys.argv[2:] or sorted(glob.glob(os.path.join(LOG_DIR, "push_capture_*.log")))[-1:]
        if not logs:
            sys.exit(f"no push_capture_*.log in {LOG_DIR}")
        summary(logs[0])
    else:
        capture(float(sys.argv[1]) if len(sys.argv) > 1 else 15)
