import os
import sys
import json
import time
import zipfile
import threading
import subprocess
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer

DB_FILE = "campuspool_live_db.json"
ZIP_FILE = "CampusPool_Project.zip"
DB_LOCK = threading.Lock()

DEFAULT_USERS = [
    {"prn": 124101, "name": "Aarav Kulkarni", "email": "aarav.kulkarni@vit.edu", "password": "pass", "role": "Student", "dept": "CS", "year": "SY", "div": "A", "gender": "M", "rating": 4.9, "friends": [124102, 124103, 124105]},
    {"prn": 124102, "name": "Riya Deshmukh", "email": "riya.deshmukh@vit.edu", "password": "pass", "role": "Student", "dept": "CS", "year": "SY", "div": "A", "gender": "F", "rating": 4.95, "friends": [124101, 124103, 124104]},
    {"prn": 124103, "name": "Kabir Joshi", "email": "kabir.joshi@vit.edu", "password": "pass", "role": "Student", "dept": "IT", "year": "SY", "div": "B", "gender": "M", "rating": 4.8, "friends": [124101, 124102]},
    {"prn": 124104, "name": "Ananya Nair", "email": "ananya.nair@vit.edu", "password": "pass", "role": "Student", "dept": "ENTC", "year": "TY", "div": "A", "gender": "F", "rating": 4.85, "friends": [124102]},
    {"prn": 124105, "name": "Rohan Patil", "email": "rohan.patil@vit.edu", "password": "pass", "role": "Student", "dept": "CS", "year": "SY", "div": "B", "gender": "M", "rating": 4.75, "friends": [124101]},
    {"prn": 900201, "name": "Prof. S. Gokhale", "email": "s.gokhale@vit.edu", "password": "pass", "role": "Faculty", "dept": "CS", "year": "Faculty", "div": "A", "gender": "M", "rating": 5.0, "friends": [124101]}
]

DEFAULT_RIDES = [
    {"id": 501, "driverPrn": 124101, "origin": "VIT_GATE", "dest": "PUNE_JN", "timeStr": "17:30", "vehicle": "Cab", "seatsLeft": 3, "totalSeats": 4, "restriction": "ALL", "urgency": 1, "note": "Evening Shatabdi / Intercity train drop"},
    {"id": 502, "driverPrn": 124102, "origin": "HOSTEL", "dest": "KOTHRUD", "timeStr": "18:00", "vehicle": "Cab", "seatsLeft": 2, "totalSeats": 3, "restriction": "GIRLS_ONLY", "urgency": 2, "note": "Direct drop via Swargate Metro"},
    {"id": 503, "driverPrn": 124103, "origin": "VIT_GATE", "dest": "SWARGATE", "timeStr": "08:15", "vehicle": "Bike", "seatsLeft": 1, "totalSeats": 1, "restriction": "FRIENDS_FOAF", "urgency": 1, "note": "Morning 8:30 AM lab commute, extra helmet available"},
    {"id": 504, "driverPrn": 124105, "origin": "KATRAJ", "dest": "VIT_GATE", "timeStr": "08:00", "vehicle": "Auto", "seatsLeft": 2, "totalSeats": 3, "restriction": "SAME_BRANCH", "urgency": 2, "note": "Daily morning shared auto from Katraj Chowk"},
    {"id": 505, "driverPrn": 900201, "origin": "VIT_GATE", "dest": "VIMAN", "timeStr": "17:00", "vehicle": "Cab", "seatsLeft": 3, "totalSeats": 4, "restriction": "FACULTY_ONLY", "urgency": 3, "note": "Staff carpool towards Pune Airport / Viman Nagar"}
]

DEFAULT_REQUESTS = [
    {"reqId": 901, "rideId": 501, "passengerPrn": 124103, "requestedAt": "16:50", "pickupNote": "Waiting near VIT Main Gate security cabin"}
]

DEFAULT_HISTORY = [
    {"refId": 301, "rideId": 490, "passengerPrn": 124102, "driverPrn": 124101, "routeLabel": "VIT Main Gate → Swargate Metro", "timeStr": "Yesterday, 18:10", "fare": 32, "vehicle": "Cab"}
]

def save_db(data):
    """Writes database to disk and forces an OS disk flush so data is never lost."""
    temp_file = DB_FILE + ".tmp"
    with open(temp_file, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2)
        f.flush()
        os.fsync(f.fileno())
    os.replace(temp_file, DB_FILE)

def load_db():
    """Loads existing persistent database from disk, or initializes it once if missing."""
    if os.path.exists(DB_FILE):
        try:
            with open(DB_FILE, "r", encoding="utf-8") as f:
                data = json.load(f)
                if isinstance(data, dict) and data.get("users") and data.get("rides"):
                    return data
        except Exception as e:
            print(f"[DB WARNING] Could not read {DB_FILE}: {e}")

    initial_db = {
        "version": int(time.time() * 1000),
        "lastActor": "System",
        "lastAction": "Initialized persistent database",
        "users": DEFAULT_USERS,
        "rides": DEFAULT_RIDES,
        "requests": DEFAULT_REQUESTS,
        "history": DEFAULT_HISTORY
    }
    save_db(initial_db)
    return initial_db

def merge_users_by_prn(existing_users, incoming_users):
    """Ensures no registered user account is ever accidentally erased by another tab."""
    merged = {}
    for u in (existing_users or []):
        if "prn" in u:
            merged[int(u["prn"])] = u
    for u in (incoming_users or []):
        if "prn" in u:
            prn = int(u["prn"])
            if prn in merged:
                # Preserve existing password if incoming doesn't specify a new one
                existing_pwd = merged[prn].get("password", "pass")
                merged[prn].update(u)
                if not u.get("password"):
                    merged[prn]["password"] = existing_pwd
            else:
                merged[prn] = u
    return list(merged.values())

def build_project_zip():
    files_to_zip = ["index.html", "campuspool_engine.cpp", "server.py", DB_FILE]
    with zipfile.ZipFile(ZIP_FILE, "w", zipfile.ZIP_DEFLATED) as zf:
        for fname in files_to_zip:
            if os.path.exists(fname):
                zf.write(fname)

class CampusPoolBackend(SimpleHTTPRequestHandler):
    def log_message(self, format, *args):
        pass

    def _send_json(self, status_code, payload):
        body = json.dumps(payload).encode("utf-8")
        self.send_response(status_code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Cache-Control", "no-store, no-cache, must-revalidate, max-age=0")
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_OPTIONS(self):
        self._send_json(200, {"ok": True})

    def do_GET(self):
        if self.path.startswith("/api/health"):
            exe = "campuspool_engine.exe" if os.name == "nt" else "./campuspool_engine"
            self._send_json(200, {"ok": True, "cppEngineReady": os.path.exists(exe)})
            return

        if self.path.startswith("/api/state"):
            with DB_LOCK:
                data = load_db()
            self._send_json(200, data)
            return

        if self.path.startswith("/api/cpp-engine"):
            exe = "campuspool_engine.exe" if os.name == "nt" else "./campuspool_engine"
            if os.path.exists(exe):
                try:
                    res = subprocess.run([exe, "--json"], capture_output=True, text=True, timeout=5)
                    if res.returncode == 0 and res.stdout.strip():
                        self.send_response(200)
                        self.send_header("Content-Type", "application/json")
                        self.send_header("Cache-Control", "no-store")
                        self.end_headers()
                        self.wfile.write(res.stdout.encode("utf-8"))
                    else:
                        self._send_json(500, {"error": "C++ engine execution failed", "stderr": res.stderr})
                except Exception as e:
                    self._send_json(500, {"error": str(e)})
            else:
                self._send_json(404, {"error": "Compile campuspool_engine.cpp first"})
            return

        if self.path.startswith("/download-zip"):
            build_project_zip()
            if os.path.exists(ZIP_FILE):
                with open(ZIP_FILE, "rb") as f:
                    data = f.read()
                self.send_response(200)
                self.send_header("Content-Type", "application/zip")
                self.send_header("Content-Disposition", f'attachment; filename="{ZIP_FILE}"')
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)
                return

        return super().do_GET()

    def do_POST(self):
        if self.path.startswith("/api/sync"):
            try:
                content_length = int(self.headers.get("Content-Length", 0))
                if content_length <= 0 or content_length > 2_000_000:
                    self._send_json(400, {"error": "Invalid Content-Length"})
                    return
                raw_body = self.rfile.read(content_length).decode("utf-8")
                incoming = json.loads(raw_body)
                if not isinstance(incoming, dict):
                    self._send_json(400, {"error": "Payload must be a JSON object"})
                    return
            except Exception as e:
                self._send_json(400, {"error": f"Invalid JSON payload: {e}"})
                return

            with DB_LOCK:
                db = load_db()
                db["version"] = int(time.time() * 1000)
                db["lastActor"] = str(incoming.get("actor", "Campus Member"))[:80]
                db["lastAction"] = str(incoming.get("action", "Updated state"))[:120]

                # Merge users by PRN so registered accounts are NEVER lost
                if incoming.get("users") is not None:
                    db["users"] = merge_users_by_prn(db.get("users"), incoming["users"])
                if incoming.get("rides") is not None:
                    db["rides"] = incoming["rides"]
                if incoming.get("requests") is not None:
                    db["requests"] = incoming["requests"]
                if incoming.get("history") is not None:
                    db["history"] = incoming["history"]

                save_db(db)
                print(f"[SAVED TO DISK] {db['lastActor']} -> {db['lastAction']} | Users: {len(db['users'])} | Rides: {len(db['rides'])}")
                self._send_json(200, {"ok": True, "version": db["version"], "users": db["users"]})
            return

        self._send_json(404, {"error": "Unknown endpoint"})

if __name__ == "__main__":
    # Optional flag if you ever want to reset the database manually: python server.py --reset-db
    if "--reset-db" in sys.argv and os.path.exists(DB_FILE):
        os.remove(DB_FILE)
        print("[DB RESET] Deleted old campuspool_live_db.json")

    db_now = load_db()
    build_project_zip()
    PORT = int(os.environ.get("PORT", 8000))
    print("================================================================")
    print(" CampusPool Permanent-Database Server Running!")
    print(f" -> Database File     : ./{DB_FILE} (Saved permanently on disk)")
    print(f" -> Registered Users  : {len(db_now.get('users', []))} accounts loaded")
    print(f" -> Active Rides      : {len(db_now.get('rides', []))} rides loaded")
    print(f" -> Open URL          : http://localhost:{PORT}")
    print("================================================================")
    ThreadingHTTPServer(("0.0.0.0", PORT), CampusPoolBackend).serve_forever()