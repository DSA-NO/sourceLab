import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np
import uproot

PROJECT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PROJECT / "analysis"))

from summarize_electron_steps import format_report, summarize


def write_fixture(path, *, missing=False, empty=False):
    rows = []
    edges = [(0., 0.005), (0.005, 0.01), (0.01, 0.035), (0.035, 0.07), (0.07, -1.)]
    for worker in (0, 1):
        for region in range(5):
            for bin_id, (lower, upper) in enumerate(edges):
                if empty or (missing and worker == 1 and region == 4 and bin_id == 2):
                    continue
                count, total, maximum = ((2, 0.005, 0.003), (1, 0.006, 0.006),
                                         (1, 0.02, 0.02), (0, 0., 0.),
                                         (0, 0., 0.))[bin_id] if region == 0 else (0, 0., 0.)
                rows.append((worker, region, bin_id, lower, upper, count, total, maximum))
    with uproot.recreate(path) as root:
        root.mktree("runinfo", {"ThreadId": "int32"}).extend({"ThreadId": [0, 1]})
        types = {"ThreadId": "int32", "Region": "int32", "Bin": "int32",
                 "LowerMm": "float64", "UpperMm": "float64", "Count": "float64",
                 "TotalLengthMm": "float64", "MaxLengthMm": "float64"}
        tree = root.mktree("electron_steps", types)
        if rows:
            tree.extend({name: np.array([row[i] for row in rows], dtype=dtype)
                         for i, (name, dtype) in enumerate(types.items())})


class ElectronStepTests(unittest.TestCase):
    def test_pools_workers_and_reports_bin_intervals(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "steps.root"
            write_fixture(path)
            report = format_report(summarize(path))
            self.assertIn("0  8  7.75  [0, 5)  [10, 35)  [10, 35)  20  "
                          "50.00%  25.00%  0.00%  0.00%", report)
            self.assertIn("1  0  n/a", report)

    def test_missing_and_disabled_diagnostics_fail_explicitly(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "steps.root"
            write_fixture(path, missing=True)
            with self.assertRaisesRegex(ValueError, "Missing electron step histogram bin"):
                summarize(path)
            path.unlink()
            write_fixture(path, empty=True)
            result = subprocess.run(
                [sys.executable, str(PROJECT / "analysis" / "summarize_electron_steps.py"), str(path)],
                capture_output=True, text=True, check=False,
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("enable the diagnostic", result.stderr)

    @unittest.skipUnless(os.environ.get("SOURCE_LAB_TEST_APP"), "SOURCE_LAB_TEST_APP not set")
    def test_opt_in_preserves_scores_in_multithreaded_run(self):
        executable = Path(os.environ["SOURCE_LAB_TEST_APP"]).resolve()
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)
            roots = []
            for enabled in (False, True):
                macro = output / f"steps-{enabled}.mac"
                macro.write_text(
                    "/random/setSeeds 12345 67890\n"
                    f"/sourceLab/diagnostic/electronSteps {'true' if enabled else 'false'}\n"
                    f"/sourceLab/output/tag steps-{enabled}\n"
                    "/run/setCut 0.003 mm\n"
                    f"/control/execute {PROJECT / 'macros' / 'setup-source-geometry.mac'}\n"
                    f"/control/execute {PROJECT / 'macros' / 'source-cs137.mac'}\n"
                    "/run/beamOn 100\n",
                    encoding="utf-8",
                )
                env = dict(os.environ, LAB_OUTPUT_DIR=str(output))
                run = subprocess.run([str(executable), "-t", "2", "-b", str(macro)],
                                     env=env, capture_output=True, text=True, check=True)
                matches = re.findall(r"^Output path:\s*(.+)$", run.stdout, re.MULTILINE)
                self.assertEqual(len(matches), 1)
                roots.append(Path(matches[0]))
            with uproot.open(roots[0]) as disabled, uproot.open(roots[1]) as enabled:
                self.assertEqual(disabled["electron_steps"].num_entries, 0)
                self.assertGreater(enabled["electron_steps"].num_entries, 0)
                scores = []
                for root in (disabled, enabled):
                    rows = root["water_regions"].arrays(library="np")
                    scores.append(sorted(
                        (int(rows["EventId"][i]), int(rows["Region"][i]),
                         float(rows["Dose"][i]), float(rows["Edep"][i]), float(rows["TrackL"][i]))
                        for i in range(len(rows["EventId"]))
                    ))
                self.assertEqual(scores[0], scores[1])
            self.assertGreater(sum(row[2] for bins in summarize(roots[1]).values() for row in bins), 0)


if __name__ == "__main__":
    unittest.main()
