"""
SpineGuard 3D Wi-Fi Bridge & Web Server (Python 3 stdlib only)
Serves the Spark Admin 3D Spine UI on http://localhost:8080 and bridges
commands + telemetry over Wi-Fi TCP to the BGK-RA6E2 + DA16600.
"""
import http.server
import json
import os
import socket
import struct
import subprocess
import threading
import time

ROOT_DIR = os.path.dirname(os.path.abspath(__file__))
RAM_BIN = os.path.join(ROOT_DIR, "ram_status.bin")
JLINK_EXE = r"C:\Program Files\SEGGER\JLink_V960\JLink.exe"

state_lock = threading.Lock()
shared = {
    "board_ip": "192.168.137.202",
    "tcp_port": 5000,
    "wifi_connected": False,
    "mpu_ok": [0, 0, 0],
    "pitch": [0.0, 0.0, 0.0],
    "roll": [0.0, 0.0, 0.0],
    "slouch_deg": 0,
    "threshold_deg": 15,
    "vibrator_on": False,
    "sim_mode": True,
    "sim_angles": [4.0, 6.0, 3.0],
    "last_tx": "",
    "alert_active": False,
}

tcp_sock = None
tcp_lock = threading.Lock()


def send_wifi_cmd(cmd: str) -> bool:
    global tcp_sock
    with tcp_lock:
        for attempt in range(2):
            try:
                if tcp_sock is None:
                    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
                    s.settimeout(2.5)
                    s.connect((shared["board_ip"], int(shared["tcp_port"])))
                    tcp_sock = s
                tcp_sock.sendall((cmd.strip() + "\r\n").encode("ascii"))
                with state_lock:
                    shared["wifi_connected"] = True
                    shared["last_tx"] = cmd.strip()
                return True
            except Exception:
                if tcp_sock:
                    try:
                        tcp_sock.close()
                    except Exception:
                        pass
                    tcp_sock = None
        with state_lock:
            shared["wifi_connected"] = False
        return False


def parse_ram_bin():
    if not os.path.exists(RAM_BIN):
        return
    try:
        with open(RAM_BIN, "rb") as f:
            b = f.read(104)
        if len(b) < 92:
            return
        magic, st, pmod, log_len = struct.unpack_from("<IIII", b, 0)
        if magic != 0x57494649:
            return
        ip_raw = b[16:48].split(b"\x00", 1)[0].decode("ascii", errors="ignore").strip()
        p0, p1, p2 = struct.unpack_from("<iii", b, 48)
        r0, r1, r2 = struct.unpack_from("<iii", b, 60)
        m0, m1, m2, vib = struct.unpack_from("<BBBB", b, 72)
        slouch, thresh, port = struct.unpack_from("<iiI", b, 76)
        with state_lock:
            if ip_raw:
                shared["board_ip"] = ip_raw
            if 5000 <= port <= 5010:
                shared["tcp_port"] = port
            if m0 in (0, 1) and m1 in (0, 1) and m2 in (0, 1):
                shared["mpu_ok"] = [int(m0), int(m1), int(m2)]
                if any(shared["mpu_ok"]):
                    shared["sim_mode"] = False
                    shared["pitch"] = [p0 / 10.0, p1 / 10.0, p2 / 10.0]
                    shared["roll"] = [r0 / 10.0, r1 / 10.0, r2 / 10.0]
                    shared["slouch_deg"] = slouch
                    shared["vibrator_on"] = bool(vib)
    except Exception:
        pass


class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=ROOT_DIR, **kwargs)

    def log_message(self, format, *args):
        pass

    def end_headers(self):
        self.send_header("Cache-Control", "no-store, no-cache, must-revalidate, max-age=0")
        super().end_headers()

    def _send_json(self, obj, code=200):
        data = json.dumps(obj).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path == "/api/status":
            parse_ram_bin()
            with state_lock:
                if shared["sim_mode"]:
                    max_ang = max(abs(a) for a in shared["sim_angles"])
                    shared["pitch"] = list(shared["sim_angles"])
                    shared["slouch_deg"] = round(max_ang, 1)
                shared["alert_active"] = shared["slouch_deg"] >= shared["threshold_deg"]
                snap = dict(shared)
            self._send_json(snap)
        else:
            super().do_GET()

    def do_POST(self):
        length = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(length).decode("utf-8") if length > 0 else "{}"
        try:
            payload = json.loads(body)
        except Exception:
            payload = {}

        if self.path == "/api/vibrator":
            mode = str(payload.get("mode", "pulse")).lower()
            cmd = "VIB:PULSE"
            if mode == "on":
                cmd = "VIB:ON"
                with state_lock:
                    shared["vibrator_on"] = True
            elif mode == "off":
                cmd = "VIB:OFF"
                with state_lock:
                    shared["vibrator_on"] = False
            else:
                with state_lock:
                    shared["vibrator_on"] = True
            ok = send_wifi_cmd(cmd)
            self._send_json({"ok": ok, "cmd": cmd, "board_ip": shared["board_ip"], "port": shared["tcp_port"]})
            if mode == "pulse":
                def reset_vib():
                    time.sleep(0.9)
                    with state_lock:
                        shared["vibrator_on"] = False
                threading.Thread(target=reset_vib, daemon=True).start()
            return

        if self.path == "/api/calibrate":
            with state_lock:
                shared["sim_angles"] = [0.0, 0.0, 0.0]
            ok = send_wifi_cmd("CAL")
            self._send_json({"ok": ok})
            return

        if self.path == "/api/threshold":
            val = int(payload.get("threshold", 15))
            with state_lock:
                shared["threshold_deg"] = max(5, min(45, val))
            self._send_json({"ok": True, "threshold_deg": shared["threshold_deg"]})
            return

        if self.path == "/api/simulate":
            angles = payload.get("angles", [0, 0, 0])
            sim = bool(payload.get("sim_mode", True))
            trigger = False
            with state_lock:
                shared["sim_mode"] = sim
                shared["sim_angles"] = [float(angles[0]), float(angles[1]), float(angles[2])]
                slouch = max(abs(a) for a in shared["sim_angles"])
                if slouch >= shared["threshold_deg"] and not shared["alert_active"]:
                    trigger = True
                    shared["vibrator_on"] = True
                shared["alert_active"] = slouch >= shared["threshold_deg"]
            if trigger:
                send_wifi_cmd("VIB:PULSE")
                def reset_v():
                    time.sleep(0.9)
                    with state_lock:
                        shared["vibrator_on"] = False
                threading.Thread(target=reset_v, daemon=True).start()
            self._send_json({"ok": True, "triggered_vibrator": trigger})
            return

        self._send_json({"error": "unknown endpoint"}, 404)


if __name__ == "__main__":
    parse_ram_bin()
    print(f"SpineGuard 3D UI -> http://localhost:8080  (Wi-Fi Target: {shared['board_ip']}:{shared['tcp_port']})")
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 8080), Handler)
    server.serve_forever()
