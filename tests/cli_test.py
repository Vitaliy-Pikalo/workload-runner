"""Exercise the public CLI with real child processes and parse its JSON."""

import base64
import json
import signal
import subprocess
import sys
import unittest
import tempfile
from pathlib import Path

RUNNER, FIXTURE = sys.argv[1:3]
sys.argv = sys.argv[:1]


def invoke(*args):
    return subprocess.run([RUNNER, *args], capture_output=True, timeout=5, check=False)


class CliTests(unittest.TestCase):
    def test_cgroup_inspection_does_not_trust_plain_directory(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for name, value in (("cgroup.controllers", "cpu memory pids\n"),
                                ("cgroup.subtree_control", "\n"), ("cgroup.type", "domain\n")):
                (root / name).write_text(value)
            before = {p.name: p.read_bytes() for p in root.iterdir()}
            process = invoke("--inspect-cgroup", directory)
            self.assertEqual(process.returncode, 3)
            self.assertIn(b"filesystem=other", process.stdout)
            self.assertIn(b"delegation=not_verified", process.stdout)
            self.assertEqual(before, {p.name: p.read_bytes() for p in root.iterdir()})
        self.assertEqual(invoke("--inspect-cgroup").returncode, 2)
        self.assertEqual(invoke("--inspect-cgroup", directory).returncode, 125)

    def result(self, process):
        self.assertEqual(process.stderr, b"")
        return json.loads(process.stdout)

    def test_nonzero_exit(self):
        process = invoke("--", FIXTURE, "exit", "42")
        self.assertEqual(process.returncode, 42)
        result = self.result(process)
        self.assertEqual(result["status"], "exited")
        self.assertEqual(result["exit_code"], 42)
        self.assertIsNone(result["signal"])
        self.assertFalse(result["timed_out"])
        self.assertTrue(result["output_complete"])

    def test_timeout_and_voluntary_124_are_distinct(self):
        process = invoke("--timeout-ms", "150", "--grace-ms", "50", "--", FIXTURE, "ignore-term")
        self.assertEqual(process.returncode, 124)
        result = self.result(process)
        self.assertTrue(result["timed_out"])
        self.assertTrue(result["timeout_escalated"])
        self.assertEqual(result["signal"], signal.SIGKILL)
        self.assertGreaterEqual(result["elapsed_ms"], 200)
        self.assertLess(result["elapsed_ms"], 3000)
        self.assertEqual(base64.b64decode(result["stdout"]["data"]), b"ready\n")
        voluntary = invoke("--", FIXTURE, "exit", "124")
        self.assertEqual(voluntary.returncode, 124)
        self.assertFalse(self.result(voluntary)["timed_out"])

    def test_successful_term_handler_still_reports_timeout(self):
        process = invoke("--timeout-ms", "150", "--", FIXTURE, "handle-term")
        self.assertEqual(process.returncode, 124)
        result = self.result(process)
        self.assertEqual(result["exit_code"], 0)
        self.assertTrue(result["timed_out"])

    def test_zero_timeout_is_disabled(self):
        process = invoke("--timeout-ms", "0", "--", FIXTURE, "sleep", "30")
        self.assertEqual(process.returncode, 0)
        self.assertFalse(self.result(process)["timed_out"])

    def test_zero_grace_is_immediate_escalation(self):
        process = invoke("--timeout-ms", "150", "--grace-ms", "0", "--", FIXTURE, "ignore-term")
        self.assertEqual(process.returncode, 124)
        self.assertEqual(self.result(process)["signal"], signal.SIGKILL)

    def test_duration_validation(self):
        for option in ("--timeout-ms", "--grace-ms", "--drain-ms"):
            for value in ("-1", "+1", "", "1ms", "86400001", "99999999999999999999999"):
                with self.subTest(option=option, value=value):
                    process = invoke(option, value, "--", FIXTURE, "exit", "0")
                    self.assertEqual(process.returncode, 2)
                    self.assertEqual(process.stdout, b"")
            self.assertEqual(invoke(option, "86400000", "--", FIXTURE, "exit", "0").returncode, 0)

    def test_signal(self):
        process = invoke("--", FIXTURE, "signal")
        self.assertEqual(process.returncode, 128 + signal.SIGTERM)
        result = self.result(process)
        self.assertEqual(result["status"], "signaled")
        self.assertEqual(result["signal"], signal.SIGTERM)
        self.assertIsNone(result["exit_code"])

    def test_missing_executable_differs_from_child_127(self):
        missing = invoke("--", "/workload-runner-nonexistent-command")
        self.assertEqual(missing.returncode, 125)
        self.assertEqual(missing.stdout, b"")
        self.assertIn(b"spawn", missing.stderr)
        child = invoke("--", FIXTURE, "exit", "127")
        self.assertEqual(child.returncode, 127)
        self.assertEqual(self.result(child)["exit_code"], 127)

    def test_binary_output_and_independent_stderr(self):
        process = invoke("--", FIXTURE, "binary")
        self.assertEqual(process.returncode, 0)
        result = self.result(process)
        for name, expected in (("stdout", b"a\0b\xff"), ("stderr", b"error\n")):
            capture = result[name]
            self.assertEqual(capture["encoding"], "base64")
            self.assertEqual(base64.b64decode(capture["data"], validate=True), expected)
            self.assertEqual(capture["bytes_seen"], len(expected))
            self.assertFalse(capture["truncated"])

    def test_large_output_is_drained_after_truncation(self):
        emitted = 3 * 1024 * 1024
        process = invoke("--output-limit", "1000", "--", FIXTURE, "flood", str(emitted))
        self.assertEqual(process.returncode, 0)
        result = self.result(process)
        for name, byte in (("stdout", b"O"), ("stderr", b"E")):
            capture = result[name]
            self.assertEqual(base64.b64decode(capture["data"]), byte * 1000)
            self.assertEqual(capture["bytes_retained"], 1000)
            self.assertEqual(capture["bytes_seen"], emitted)
            self.assertTrue(capture["truncated"])

    def test_zero_limit(self):
        process = invoke("--output-limit", "0", "--", FIXTURE, "flood", "100000")
        self.assertEqual(process.returncode, 0)
        for name in ("stdout", "stderr"):
            capture = self.result(process)[name]
            self.assertEqual(capture["data"], "")
            self.assertEqual(capture["bytes_seen"], 100000)
            self.assertTrue(capture["truncated"])

    def test_base64_tail_lengths(self):
        for size in range(8):
            with self.subTest(size=size):
                process = invoke("--", FIXTURE, "flood", str(size))
                result = self.result(process)
                self.assertEqual(base64.b64decode(result["stdout"]["data"], validate=True), b"O" * size)

    def test_literal_arguments(self):
        process = invoke("--", FIXTURE, "args", "a b", "", "$(echo bad)", "*", "--output-limit")
        self.assertEqual(process.returncode, 0)
        self.assertEqual(base64.b64decode(self.result(process)["stdout"]["data"]),
                         b"3:a b0:11:$(echo bad)1:*14:--output-limit")

    def test_invalid_usage(self):
        cases = [(), ("--",), ("--", ""), (FIXTURE,), ("--unknown",),
                 ("--output-limit",), ("--output-limit", "-1", "--", FIXTURE),
                 ("--output-limit", "+1", "--", FIXTURE),
                 ("--output-limit", "1x", "--", FIXTURE),
                 ("--output-limit", "", "--", FIXTURE),
                 ("--output-limit", "67108865", "--", FIXTURE),
                 ("--output-limit", "99999999999999999999999", "--", FIXTURE)]
        for args in cases:
            with self.subTest(args=args):
                process = invoke(*args)
                self.assertEqual(process.returncode, 2)
                self.assertEqual(process.stdout, b"")
                self.assertIn(b"Usage:", process.stderr)

    def test_help(self):
        process = invoke("--help")
        self.assertEqual(process.returncode, 0)
        self.assertIn(b"Usage:", process.stdout)
        self.assertEqual(process.stderr, b"")


if __name__ == "__main__":
    unittest.main()
