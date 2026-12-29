import base64
import json
from pathlib import Path
import sqlite3
import tempfile
import threading
import unittest
from urllib.request import Request, urlopen
from urllib.error import HTTPError

from profile_manager import CrewStore, ProfileServer, ROLES, pin_hash

# One transparent 1x1 PNG.
PNG = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jP3sAAAAASUVORK5CYII="


class ProfileManagerTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name) / "Crew.sqlite3"
        self.state = dict(schema=1, pin=pin_hash("salt", "1234"), salt="salt",
                          profiles=[dict(id="OLD", name="Existing", birthday="2000-01-01", archived=False,
                                         created="2026-01-01", Pilot=1, **{"Co-Pilot": 1, "Engineer": 1}, extra="keep")],
                          runs=[dict(id="OLD_RUN", seats=[dict(profile="OLD", role="Pilot")])])
        with sqlite3.connect(self.path) as db:
            db.execute("CREATE TABLE crew_state(id INTEGER PRIMARY KEY, payload TEXT NOT NULL)")
            db.execute("INSERT INTO crew_state VALUES(1, ?)", (json.dumps(self.state),))
        self.running = False
        self.store = CrewStore(self.path, lambda: self.running)

    def form(self, **extra):
        return dict(name="New crew", birthday="2022-07-10", archived=False,
                    **{key: value for role in ROLES for key, value in [(role, 1), (role+"Locked", False)]}, **extra)

    def test_add_edit_archive_and_picture(self):
        self.assertTrue(self.store.verify_pin("1234"))
        self.assertFalse(self.store.verify_pin("4321"))
        new = self.store.save_profile(self.form(image=PNG))
        self.assertEqual(self.store.portrait(new["id"])[0], base64.b64decode(PNG))
        edit = self.form(id=new["id"], revision=new["revision"])
        edit.update(name="Updated", Pilot=2, PilotLocked=True, archived=True)
        saved = self.store.save_profile(edit)
        self.assertTrue(saved["archived"])
        self.assertTrue(saved["PilotLocked"])
        self.assertEqual(saved["Pilot"], 2)
        self.assertEqual(new["picture"], saved["picture"])
        self.assertEqual(self.store.state()["runs"], self.state["runs"])
        self.assertEqual(self.store.state()["pin"], self.state["pin"])
        self.assertEqual(self.store.state()["profiles"][0], self.state["profiles"][0])
        with self.assertRaisesRegex(ValueError, "changed"):
            self.store.save_profile(edit)
        edit["revision"] = saved["revision"]
        edit["archived"] = False
        edit["remove_picture"] = True
        saved = self.store.save_profile(edit)
        self.assertNotIn("picture", saved)
        self.assertFalse(saved["archived"])

    def test_running_game_and_invalid_data_leave_database_unchanged(self):
        self.running = True
        with self.assertRaisesRegex(ValueError, "Close SpaceshipGame"):
            self.store.save_profile(self.form())
        self.running = False
        for changes in ({"birthday": "2023-02-30"}, {"Engineer": 5}, {"image": "bm90LWltYWdl"}):
            form = self.form()
            form.update(changes)
            with self.assertRaises(ValueError):
                self.store.save_profile(form)
        self.assertEqual(self.store.state(), self.state)

    def test_reorder_preserves_profiles_and_history(self):
        new = self.store.save_profile(self.form())
        self.store.reorder([new["id"], "OLD"], ["OLD", new["id"]])
        self.assertEqual([p["id"] for p in self.store.profiles()], [new["id"], "OLD"])
        self.assertEqual(self.store.state()["runs"], self.state["runs"])
        with self.assertRaises(ValueError):
            self.store.reorder(["OLD", new["id"]], ["OLD", new["id"]])

    def test_existing_unknown_profile_fields_survive(self):
        old = self.store.profiles()[0]
        self.store.save_profile(self.form(id=old["id"], revision=old["revision"]))
        self.assertEqual(self.store.state()["profiles"][0]["extra"], "keep")
        self.assertEqual(self.store.state()["runs"], self.state["runs"])

    def test_http_pin_and_stale_save(self):
        with ProfileServer(self.store) as server:
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                def get(route):
                    return json.loads(urlopen(server.url + route, timeout=4).read())
                def post(route, body):
                    return json.loads(urlopen(Request(server.url + route, json.dumps(body).encode(),
                        {"Content-Type": "application/json", "Origin": f"http://127.0.0.1:{server.server_port}"}), timeout=4).read())
                self.assertFalse(get("status")["unlocked"])
                with self.assertRaises(HTTPError):
                    get("profiles")
                self.assertTrue(post("unlock", {"pin":"1234"})["ok"])
                self.assertEqual(len(get("profiles")["profiles"]), 1)
                new = post("save", self.form())
                self.assertEqual(len(get("profiles")["profiles"]), 2)
                self.assertEqual(new["name"], "New crew")
                self.assertTrue(post("lock", {})["ok"])
                with self.assertRaises(HTTPError):
                    get("profiles")
            finally:
                server.shutdown()
                thread.join()


if __name__ == "__main__":
    unittest.main()
