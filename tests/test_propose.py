"""Unit tests for tools/propose.py, with a fake client instead of the network."""
import json
import pathlib
import sys
import unittest
from types import SimpleNamespace

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tools"))
import propose  # noqa: E402

GOOD = {"K_X_GAIN": 5, "K_V_GAIN": 7.5, "K_THETA_GAIN": 55, "K_OMEGA_GAIN": 14,
        "rationale": "Gentler."}


def client_returning(proposal, stop_reason="end_turn"):
    content = [SimpleNamespace(type="text", text=json.dumps(proposal))]
    reply = SimpleNamespace(stop_reason=stop_reason, content=content)
    messages = SimpleNamespace(create=lambda **_: reply)
    return SimpleNamespace(beta=SimpleNamespace(messages=messages))


class ProposeTest(unittest.TestCase):
    def test_accepts_gains_in_range(self):
        self.assertEqual(propose.ask(client_returning(GOOD), "be gentle"), GOOD)

    def test_refuses_gains_out_of_range(self):
        for bad in (-1, 0, propose.GAIN_LIMIT + 1, float("nan"), float("inf")):
            with self.assertRaises(propose.ProposalError):
                propose.ask(client_returning({**GOOD, "K_X_GAIN": bad}), "")

    def test_refuses_an_unfinished_reply(self):
        for reason in ("refusal", "max_tokens"):
            with self.assertRaises(propose.ProposalError):
                propose.ask(client_returning(GOOD, reason), "")


if __name__ == "__main__":
    unittest.main()
