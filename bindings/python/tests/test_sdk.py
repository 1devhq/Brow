import json
import pathlib
import unittest
from brow import App, BrowError, Library

ROOT = pathlib.Path(__file__).resolve().parents[3]
COUNTER = json.loads((ROOT / "examples/projects/counter.brow.json").read_text())
HOST = json.loads((ROOT / "examples/projects/host.brow.json").read_text())


class SDKTests(unittest.TestCase):
    def test_native_state_and_input(self):
        with App(COUNTER) as app:
            self.assertEqual(app.state()["count"], 0)
            self.assertTrue(app.activate("inc")["ok"])
            self.assertEqual(app.state()["count"], 1)
            self.assertFalse(app.input("enabled", False, expected_revision=0)["ok"])
            self.assertTrue(app.input("enabled", False)["ok"])
            self.assertFalse(app.activate("inc")["ok"])

    def test_callback_preview_rollback(self):
        with App(HOST, callbacks={"double": lambda s, p: {"count": s["count"] * 2 + 1}}) as app:
            self.assertTrue(app.invoke("double", preview=True)["ok"])
            self.assertEqual(app.state()["count"], 0)
            self.assertTrue(app.activate("double")["ok"])
            self.assertEqual(app.state()["count"], 1)
            self.assertTrue(app.invoke("double")["ok"])
            self.assertEqual(app.state()["count"], 3)
        with App(HOST, callbacks={"double": lambda s, p: {"unknown": 2}}) as app:
            self.assertFalse(app.activate("double")["ok"])
            self.assertEqual(app.state()["count"], 0)

    def test_reject_and_lifetime(self):
        def reject(s, p):
            raise RuntimeError("host rejected")
        with App(HOST, callbacks={"double": reject}) as app:
            self.assertEqual(app.activate("double")["error"]["code"], "HOST_REJECTED")
        with self.assertRaises(BrowError):
            app.state()
        with self.assertRaises(BrowError):
            App(HOST)

    def test_agent_deny_and_validation(self):
        project = dict(COUNTER)
        project.pop("agent_actions")
        with App(project) as app:
            self.assertFalse(app.invoke("increment")["ok"])
            self.assertTrue(app.activate("inc")["ok"])
        with self.assertRaises(BrowError):
            App('{"version":1,"version":1}')
        self.assertIsInstance(Library().features, int)


if __name__ == "__main__":
    unittest.main()
