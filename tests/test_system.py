"""End-to-end tests: real processes, real message passing, a pole that can really fall.

Usage: test_system.py <build directory>

Deadlines are not asserted here. A desktop or CI scheduler misses some on its own; that
count is meaningful only on QNX. Everything else is asserted on every platform.
"""
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest

BUILD = pathlib.Path(sys.argv.pop(1)).resolve()
RATE = int(os.environ.get("BATON_RATE", "250"))
SOAK = int(os.environ.get("BATON_SOAK", "1000"))
CRASHES = int(os.environ.get("BATON_CRASHES", "5"))


class Machine:
    """Plant, front and control loop, each in its own process."""

    def __init__(self, gate=300, probation=300):
        # Unix socket paths are short, so stay out of deep temporary directories.
        self.run_dir = tempfile.mkdtemp(prefix="baton", dir="/tmp")
        self.env = {**os.environ, "BATON_RUN": self.run_dir}
        self.procs = []
        self._start("baton-plant", "-p", "1")
        self._start("baton-front", "-d", str(BUILD / "backends"), "-t", "100000",
                    "-g", str(gate), "-p", str(probation))
        self._start("baton-loop", "-r", str(RATE))
        self._wait_for_traffic()

    def _wait_for_traffic(self):
        for _ in range(200):
            code, out = self.baton("status")
            if code == 0 and not re.search(r"^Controller .* requests \d{1,2},", out, re.M):
                return
            time.sleep(0.1)
        raise TimeoutError(out)

    def _start(self, name, *args):
        self.procs.append(subprocess.Popen([str(BUILD / name), *args], env=self.env))

    def baton(self, *args, timeout=180):
        result = subprocess.run([str(BUILD / "baton"), *args], env=self.env, timeout=timeout,
                                capture_output=True, text=True)
        return result.returncode, result.stdout + result.stderr

    def counts(self):
        _, text = self.baton("report")
        rows = re.findall(r"^\| ([^|]+) \| ([^|]+) \| ([^|]+) \|$", text, re.M)
        loop_errors = re.search(r"returned an error \| (\d+)", text)
        return {name: (a, b) for name, a, b in rows}, int(loop_errors.group(1)), text

    def backend_pid(self, version):
        out = subprocess.run(["pgrep", "-P", str(self.procs[1].pid), "-f", version],
                             capture_output=True, text=True).stdout.split()
        return int(out[0]) if out else None

    def stop(self):
        for p in reversed(self.procs):
            p.terminate()
        codes = [p.wait(10) for p in self.procs]
        shutil.rmtree(self.run_dir, ignore_errors=True)
        return codes


class BatonTest(unittest.TestCase):
    def setUp(self):
        self.machine = Machine()
        self.expected_exit = [-signal.SIGTERM] * 3

    def tearDown(self):
        table, loop_errors, text = self.machine.counts()
        codes = self.machine.stop()
        self.assertEqual(loop_errors, 0, text)
        self.assertEqual(table["Requests dropped"], ("0", "0"), text)
        self.assertEqual(codes, self.expected_exit)

    def active(self):
        return self.machine.counts()[0]["Active version"]

    def test_good_controller_is_promoted(self):
        code, out = self.machine.baton("deploy", "controller", "controller-v2-lqr")
        self.assertEqual(code, 0, out)
        self.assertEqual(self.active()[0], "controller-v2-lqr")

    def test_unstable_controller_is_rejected_in_shadow(self):
        code, out = self.machine.baton("deploy", "controller", "controller-v3-unstable")
        self.assertEqual(code, 1, out)
        self.assertRegex(out, r"rejected in shadow at request #\d+: ghost fell")
        self.assertEqual(self.active()[0], "controller-v1-pd")

    def test_crash_after_promotion_rolls_back_every_time(self):
        for _ in range(CRASHES):
            code, out = self.machine.baton("deploy", "controller", "controller-v6-crash-soon",
                                           "--force")
            self.assertEqual(code, 1, out)
            # While the system writes a core file the process looks hung rather than gone.
            self.assertRegex(out, r"rolled back to controller-v1-pd at #\d+: "
                                  r"(crashed|stopped answering)")
        self.assertEqual(self.active()[0], "controller-v1-pd")

    def test_stall_after_promotion_rolls_back(self):
        code, out = self.machine.baton("deploy", "controller", "controller-v7-stall-soon",
                                       "--force")
        self.assertEqual(code, 1, out)
        self.assertIn("stopped answering", out)

    def test_driver_must_match_unless_the_change_is_declared(self):
        code, out = self.machine.baton("deploy", "actuator", "actuator-v2")
        self.assertEqual(code, 1, out)
        self.assertIn("expected exactly", out)
        code, out = self.machine.baton("deploy", "actuator", "actuator-v1.1")
        self.assertEqual(code, 0, out)
        code, out = self.machine.baton("deploy", "actuator", "actuator-v2",
                                       "--allow-change", "120")
        self.assertEqual(code, 0, out)

    def test_operator_rollback_during_and_after_probation(self):
        deploy = subprocess.Popen([str(BUILD / "baton"), "deploy", "controller",
                                   "controller-v2-lqr", "--force"],
                                  env=self.machine.env, stdout=subprocess.DEVNULL)
        time.sleep(0.4)
        _, out = self.machine.baton("rollback", "controller")
        deploy.wait(30)
        self.assertIn("rolled back to controller-v1-pd", out)
        self.assertEqual(self.active()[0], "controller-v1-pd")

        self.machine.baton("deploy", "controller", "controller-v2-lqr", "--force")
        code, out = self.machine.baton("rollback", "controller")
        self.assertEqual(code, 0, out)
        self.assertEqual(self.active()[0], "controller-v1-pd")

    def test_killed_backend_is_restarted_without_losing_a_request(self):
        for lane, version in (("controller", "controller-v1-pd"), ("actuator", "actuator-v1")):
            os.kill(self.machine.backend_pid(version), signal.SIGKILL)
            time.sleep(1.5)
        table, _, text = self.machine.counts()
        self.assertEqual(table["Restarted from checkpoint"], ("1", "1"), text)

    def test_bad_commands_are_refused(self):
        self.assertIn("no previous version", self.machine.baton("rollback", "controller")[1])
        self.assertIn("cannot start",
                      self.machine.baton("deploy", "controller", "../controller-v1-pd")[1])
        self.assertIn("cannot start", self.machine.baton("deploy", "controller", "missing")[1])
        self.assertEqual(self.machine.baton("deploy", "wheel", "v1")[0], 2)

    def test_soak(self):
        code, out = self.machine.baton("soak", "controller", "controller-v2-lqr", str(SOAK))
        self.assertEqual(code, 0, out)
        table, _, text = self.machine.counts()
        self.assertEqual(table["Swaps"][0], str(SOAK), text)

    def test_the_pole_never_falls_through_all_of_it(self):
        self.machine.baton("deploy", "controller", "controller-v2-lqr")
        self.machine.baton("deploy", "actuator", "actuator-v2", "--allow-change", "120")
        self.machine.baton("deploy", "controller", "controller-v6-crash-soon", "--force")
        self.machine.baton("soak", "controller", "controller-v1-pd", "100")
        table, _, text = self.machine.counts()
        self.assertIn("| Times the pole fell | 0 |", text)


if __name__ == "__main__":
    unittest.main(verbosity=2)
