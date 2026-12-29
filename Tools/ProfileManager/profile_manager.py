"""Local profile editor for the shared SpaceshipGame crew database."""
from __future__ import annotations

import argparse
import base64
import datetime as dt
import hashlib
import hmac
import json
import os
from pathlib import Path
import secrets
import sqlite3
import subprocess
import sys
import threading
import time
import uuid
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROLES = ("Pilot", "Co-Pilot", "Engineer")
MAX_IMAGE = 8 * 1024 * 1024
PAGE = Path(__file__).with_name("index.html")


def default_database():
    home = Path.home()
    if sys.platform == "darwin":
        candidates = [
            home / "Library/Containers/com.YourCompany.SpaceshipGame/Data/Library/Application Support/Epic/SpaceshipGameCrew/Crew.sqlite3",
            home / "Library/Application Support/Epic/SpaceshipGameCrew/Crew.sqlite3",
        ]
    elif os.name == "nt":
        local = Path(os.environ.get("LOCALAPPDATA", home / "AppData/Local"))
        candidates = [local / "SpaceshipGameCrew/Crew.sqlite3", local / "Epic/SpaceshipGameCrew/Crew.sqlite3"]
    else:
        candidates = [home / ".config/SpaceshipGameCrew/Crew.sqlite3"]
    return next((p for p in candidates if p.is_file()), candidates[0])


def game_running():
    if os.name == "nt":
        result = subprocess.run(["tasklist", "/FO", "CSV", "/NH"], capture_output=True, text=True, timeout=5, check=True)
        import csv
        return any(row and row[0].lower().startswith("spaceshipgame") and row[0].lower().endswith(".exe")
                   for row in csv.reader(result.stdout.splitlines()))
    result = subprocess.run(["pgrep", "-x", "SpaceshipGame"], capture_output=True, timeout=5)
    if result.returncode not in (0, 1):
        raise RuntimeError("Could not check whether the game is running.")
    return result.returncode == 0


def pin_hash(salt, pin):
    value = hashlib.sha1((salt + pin).encode("utf-8")).digest()
    for _ in range(10000):
        value = hashlib.sha1(value).digest()
    return value.hex().upper()


def profile_revision(profile):
    return hashlib.sha256(json.dumps(profile, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def now():
    return dt.datetime.now(dt.timezone.utc).isoformat(timespec="milliseconds").replace("+00:00", "Z")


def image_type(data):
    if data.startswith(b"\x89PNG\r\n\x1a\n") and data[12:16] == b"IHDR":
        return "png", "image/png"
    if data.startswith(b"\xff\xd8\xff"):
        return "jpg", "image/jpeg"
    raise ValueError("Choose a valid PNG or JPEG picture.")


class CrewStore:
    def __init__(self, path, running=game_running):
        self.path = Path(path).expanduser().resolve()
        self.running = running
        if not self.path.is_file():
            raise FileNotFoundError(f"Crew database not found: {self.path}. Open the game once or specify --database.")

    def connect(self):
        return sqlite3.connect(self.path.as_uri() + "?mode=rw", uri=True, timeout=5)

    @staticmethod
    def read(db):
        row = db.execute("SELECT payload FROM crew_state WHERE id=1").fetchone()
        if not row:
            raise ValueError("The game has not initialized its crew database.")
        data = json.loads(row[0])
        if data.get("schema") != 1 or not isinstance(data.get("profiles"), list):
            raise ValueError("Unsupported crew database format.")
        return data

    def state(self):
        with self.connect() as db:
            return self.read(db)

    def require_closed(self):
        if self.running():
            raise ValueError("Close SpaceshipGame before saving profiles, then try again.")

    def verify_pin(self, pin):
        state = self.state()
        if not state.get("pin"):
            raise ValueError("Set a Parent PIN in the game first, then reopen the manager.")
        if not isinstance(pin, str) or not 4 <= len(pin) <= 12 or not pin.isascii() or not pin.isdigit():
            return False
        return hmac.compare_digest(pin_hash(state["salt"], pin), state["pin"].upper())

    def profiles(self):
        return [dict(profile, revision=profile_revision(profile)) for profile in self.state()["profiles"]]

    def reorder(self, ids, prior_ids):
        self.require_closed()
        with self.connect() as db:
            db.execute("BEGIN IMMEDIATE")
            state = self.read(db)
            current = [profile["id"] for profile in state["profiles"]]
            if prior_ids != current:
                raise ValueError("The profile order changed. Refresh and try again.")
            if not isinstance(ids, list) or any(not isinstance(item, str) for item in ids) or sorted(ids) != sorted(current):
                raise ValueError("Invalid profile order.")
            profiles = {profile["id"]: profile for profile in state["profiles"]}
            state["profiles"] = [profiles[profile_id] for profile_id in ids]
            self.require_closed()
            db.execute("UPDATE crew_state SET payload=? WHERE id=1", (json.dumps(state, ensure_ascii=False, separators=(",", ":")),))
            db.commit()
        return {"ok": True}

    def portrait(self, profile_id):
        profile = next((p for p in self.state()["profiles"] if p["id"] == profile_id), None)
        if not profile or not profile.get("picture"):
            return None
        path = (self.path.parent / profile["picture"]).resolve()
        if not path.is_relative_to(self.path.parent) or not path.is_file() or path.stat().st_size > MAX_IMAGE:
            return None
        data = path.read_bytes()
        try:
            return data, image_type(data)[1]
        except ValueError:
            return None

    def save_profile(self, change):
        self.require_closed()
        if not isinstance(change, dict):
            raise ValueError("Invalid profile data.")
        name = change.get("name", "")
        if not isinstance(name, str):
            raise ValueError("Enter a name of 1–48 characters.")
        name = name.strip()
        if not name or len(name) > 48:
            raise ValueError("Enter a name of 1–48 characters.")
        birth = change.get("birthday", "")
        try:
            date = dt.date.fromisoformat(birth)
            if date.isoformat() != birth or date > dt.date.today():
                raise ValueError()
        except (ValueError, TypeError):
            raise ValueError("Enter a valid birthday in YYYY-MM-DD format.") from None
        for role in ROLES:
            if type(change.get(role)) is not int or change[role] not in (0, 1, 2):
                raise ValueError("Select a difficulty for each role.")
            if type(change.get(role + "Locked")) is not bool:
                raise ValueError("Invalid difficulty lock.")
        if change.get("id") is not None and not isinstance(change["id"], str):
            raise ValueError("Invalid profile ID.")
        if type(change.get("archived")) is not bool:
            raise ValueError("Invalid archive setting.")
        image = None
        if change.get("image"):
            try:
                image = base64.b64decode(change["image"], validate=True)
            except (ValueError, TypeError):
                raise ValueError("Invalid picture data.") from None
            if not 0 < len(image) <= MAX_IMAGE:
                raise ValueError("Pictures must be under 8 MB.")
            extension, _ = image_type(image)
        if change.get("remove_picture") and image:
            raise ValueError("Choose either a new picture or remove the current picture.")

        created_picture = None
        try:
            with self.connect() as db:
                db.execute("BEGIN IMMEDIATE")
                state = self.read(db)
                profile_id = change.get("id")
                if profile_id:
                    profile = next((p for p in state["profiles"] if p["id"] == profile_id), None)
                    if not profile:
                        raise ValueError("This profile no longer exists. Refresh the list.")
                    if change.get("revision") != profile_revision(profile):
                        raise ValueError("This profile changed since you opened it. Refresh before saving.")
                else:
                    profile = {"id": uuid.uuid4().hex.upper(), "created": now()}
                    state["profiles"].append(profile)
                profile.update(name=name, birthday=birth, archived=change["archived"])
                for role in ROLES:
                    profile[role] = change[role]
                    profile[role + "Locked"] = change[role + "Locked"]
                if image:
                    directory = self.path.parent / "Profile Pictures"
                    directory.mkdir(exist_ok=True)
                    created_picture = directory / f"{profile['id']}-{uuid.uuid4().hex[:12]}.{extension}"
                    created_picture.write_bytes(image)
                    profile["picture"] = created_picture.relative_to(self.path.parent).as_posix()
                elif change.get("remove_picture"):
                    profile.pop("picture", None)
                self.require_closed()
                db.execute("UPDATE crew_state SET payload=? WHERE id=1", (json.dumps(state, ensure_ascii=False, separators=(",", ":")),))
                db.commit()
        except Exception:
            if created_picture:
                created_picture.unlink(missing_ok=True)
            raise
        return dict(profile, revision=profile_revision(profile))


class ProfileServer(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, store):
        self.store = store
        self.prefix = "/" + secrets.token_urlsafe(24) + "/"
        self.unlocked = False
        self.last_attempt = 0
        self.auth_lock = threading.Lock()
        super().__init__(("127.0.0.1", 0), Handler)

    @property
    def url(self):
        return f"http://127.0.0.1:{self.server_port}{self.prefix}"


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def reply(self, status, data, kind="application/json; charset=utf-8"):
        if not isinstance(data, bytes):
            data = json.dumps(data, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("Referrer-Policy", "no-referrer")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Content-Security-Policy", "default-src 'self'; img-src 'self' blob: data:; style-src 'self' 'unsafe-inline'; script-src 'self' 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'")
        self.end_headers()
        self.wfile.write(data)

    def route(self):
        if self.headers.get("Host") != f"127.0.0.1:{self.server.server_port}" or not self.path.startswith(self.server.prefix):
            return None
        return self.path[len(self.server.prefix):].split("?", 1)[0]

    def do_GET(self):
        route = self.route()
        try:
            if route == "":
                self.reply(200, PAGE.read_bytes(), "text/html; charset=utf-8")
            elif route == "status":
                self.reply(200, {"unlocked": self.server.unlocked, "game_running": self.server.store.running()})
            elif not self.server.unlocked:
                self.reply(403, {"error": "Unlock with the Parent PIN."})
            elif route == "profiles":
                self.reply(200, {"profiles": self.server.store.profiles(), "game_running": self.server.store.running()})
            elif route and route.startswith("picture/"):
                portrait = self.server.store.portrait(route.split("/", 1)[1])
                if portrait:
                    self.reply(200, *portrait)
                else:
                    self.reply(404, {"error": "No picture."})
            else:
                self.reply(404, {"error": "Not found."})
        except (ValueError, RuntimeError, OSError, sqlite3.Error, subprocess.SubprocessError) as error:
            self.reply(400, {"error": str(error)})

    def do_POST(self):
        route = self.route()
        if route is None:
            self.reply(404, {"error": "Not found."})
            return
        if self.headers.get("Origin") != f"http://127.0.0.1:{self.server.server_port}":
            self.reply(403, {"error": "Open the local profile manager directly."})
            return
        try:
            size = int(self.headers.get("Content-Length", "0"))
            if not 0 < size <= (MAX_IMAGE * 4 // 3 + 10000):
                raise ValueError("Request is too large.")
            data = json.loads(self.rfile.read(size))
            if not isinstance(data, dict):
                raise ValueError("Invalid request.")
            if route == "unlock":
                with self.server.auth_lock:
                    timestamp = time.monotonic()
                    if timestamp - self.server.last_attempt < 2:
                        raise ValueError("Wait two seconds before trying again.")
                    self.server.last_attempt = timestamp
                    if not self.server.store.verify_pin(data.get("pin")):
                        raise ValueError("Incorrect Parent PIN.")
                    self.server.unlocked = True
                self.reply(200, {"ok": True})
            elif route == "close":
                self.reply(200, {"ok": True})
                threading.Thread(target=self.server.shutdown, daemon=True).start()
            elif not self.server.unlocked:
                self.reply(403, {"error": "Unlock with the Parent PIN."})
            elif route == "reorder":
                self.reply(200, self.server.store.reorder(data.get("ids"), data.get("prior_ids")))
            elif route == "save":
                self.reply(200, self.server.store.save_profile(data))
            elif route == "lock":
                self.server.unlocked = False
                self.reply(200, {"ok": True})
            else:
                self.reply(404, {"error": "Not found."})
        except (ValueError, RuntimeError, OSError, sqlite3.Error, subprocess.SubprocessError) as error:
            self.reply(400, {"error": str(error)})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--database", type=Path, default=default_database())
    parser.add_argument("--no-browser", action="store_true")
    args = parser.parse_args()
    with ProfileServer(CrewStore(args.database)) as server:
        print(f"Profile manager: {server.url}\nKeep this window open while editing. Close the game before saving.", flush=True)
        if not args.no_browser:
            webbrowser.open(server.url)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
