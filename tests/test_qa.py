"""The QA runner must not turn missing, partial, hanging or invalid checks green."""
import importlib.util
import json
from pathlib import Path
import sys
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("qa", Path(__file__).resolve().parents[1] / "tools/qa.py")
qa = importlib.util.module_from_spec(spec)
spec.loader.exec_module(qa)


class RunnerTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.out = Path(self.temp.name)
        self.run = qa.Run(self.out, {"profile": "smoke"})

    def tearDown(self):
        self.temp.cleanup()

    def command(self, code, **kw):
        return self.run.command("probe", [sys.executable, "-c", code], **kw)

    def test_validation_error_overrides_zero_exit(self):
        self.assertFalse(self.command("print('Validation Error: bad lifetime')"))

    def test_single_config_ignores_leftover_debug_directory(self):
        (self.out / "Debug").mkdir()
        self.assertEqual(qa.binary_directory(self.out, "CMAKE_BUILD_TYPE:STRING=Debug", "Debug"), self.out)
        self.assertEqual(qa.binary_directory(self.out, "CMAKE_CONFIGURATION_TYPES:STRING=Debug;Release", "Release"), self.out / "Release")

    def test_missing_binary_is_blocked(self):
        self.assertFalse(self.run.command("missing", [self.out / "missing-executable"]))
        self.assertEqual(self.run.tests[0]["status"], "BLOCKED")

    def test_blank_game_with_startup_error_cannot_pass(self):
        self.assertFalse(self.command("print('[ERROR] Script module could not load')", strict_errors=True))

    def test_missing_completion_marker_fails(self):
        self.assertFalse(self.command("print('started')", marker="finished"))

    def test_missing_artifact_fails(self):
        self.assertFalse(self.command("print('done')", files=[self.out / "missing.png"]))

    def test_timeout_preserves_report(self):
        self.assertFalse(self.command("import time; time.sleep(30)", timeout=.2))
        result = json.loads((self.out / "results.json").read_text())
        self.assertEqual(result["tests"][0]["status"], "FAIL")
        self.assertFalse(result["passed_requested_checks"])

    def test_zero_exit_and_artifact_are_recorded(self):
        artifact = self.out / "image.png"
        artifact.touch()
        self.assertTrue(self.command("print('finished')", marker="finished", files=[artifact]))
        self.assertTrue(json.loads((self.out / "results.json").read_text())["passed_requested_checks"])

    def test_memory_growth_ignores_warm_up_and_short_runs(self):
        def samples(values):
            return [{"seconds": 45 * (i + 1), "kib": v} for i, v in enumerate(values)]
        self.assertIsNone(qa.memory_growth(None))
        self.assertIsNone(qa.memory_growth(samples([100, 200, 300])))
        warm_up = samples([100000, 180000, 180000] + [181000] * 9)
        self.assertLess(qa.memory_growth(warm_up), qa.MEMORY_GROWTH_LIMIT)
        # The Metal command buffer leak found by a ten-minute soak.
        leak = samples([181968, 188176, 194544, 193024, 199824, 206912, 216512,
                        222816, 228992, 234560, 240160, 245456, 250832])
        self.assertGreater(qa.memory_growth(leak), qa.MEMORY_GROWTH_LIMIT)

    def test_growing_process_fails_only_with_a_limit(self):
        original, values = qa.memory_growth, []
        qa.memory_growth = lambda samples: values.append(samples) or 5000
        try:
            self.assertTrue(self.command("print('done')"))
            self.assertEqual(values, [])
            self.assertFalse(self.command("print('done')", growth_limit=2048))
        finally:
            qa.memory_growth = original
        self.assertIn("memory keeps growing", self.run.tests[-1]["detail"])


if __name__ == "__main__":
    unittest.main()
