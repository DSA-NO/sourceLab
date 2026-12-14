import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

PROJECT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PROJECT))

from analysis.run_cut_study import (
    DEFAULT_CUTS_MM,
    DEFAULT_MODELS,
    MATERIALS,
    StudyJob,
    format_optional,
    make_plan,
    render_macro,
    write_region_plots,
    write_summary_csv,
    write_summary_markdown,
)


class CutStudyTests(unittest.TestCase):
    def test_default_plan_covers_material_model_cut_matrix(self):
        jobs = make_plan(DEFAULT_MODELS, DEFAULT_CUTS_MM, tuple(MATERIALS))

        self.assertEqual(len(jobs), 24)
        self.assertEqual({job.events for job in jobs}, {10_000_000})
        self.assertEqual(
            {
                (job.material, job.model, job.cut_mm)
                for job in jobs
            },
            {
                (material, model, cut)
                for material in MATERIALS
                for model in DEFAULT_MODELS
                for cut in DEFAULT_CUTS_MM
            },
        )
        self.assertEqual(len({job.tag for job in jobs}), len(jobs))

    def test_macro_override_is_applied_before_initialization(self):
        template_path = PROJECT / "macros" / MATERIALS["water"]["macro"]
        template = template_path.read_text(encoding="utf-8")

        rendered = render_macro(
            template,
            cut_mm=0.01,
            tag="cut-study-water-option4-n100-cut-0p01mm",
            events=100,
        )

        self.assertIn("/run/setCut 0.01 mm", rendered)
        self.assertIn("/run/beamOn 100\n", rendered)
        self.assertIn(
            "/sourceLab/output/tag cut-study-water-option4-n100-cut-0p01mm",
            rendered,
        )
        self.assertLess(
            rendered.index("/run/setCut "),
            rendered.index("/control/execute setup-source-geometry.mac"),
        )

    def test_summary_handles_undefined_uncertainties(self):
        job = StudyJob(
            material="water",
            model="option4",
            cut_mm=0.01,
            events=1,
            tag="cut-study-water-option4-n1-cut-0p01mm",
            macro=PROJECT / "macros" / MATERIALS["water"]["macro"],
        )
        with tempfile.TemporaryDirectory() as directory:
            output_dir = Path(directory)
            report_path = output_dir / "reports" / "report.txt"
            row = {
                "Tag": job.tag,
                "Material": "G4_WATER",
                "EMModel": job.model,
                "ProductionCutMm": job.cut_mm,
                "Region": "whole",
                "MeanDosePerEventGy": None,
                "StdErrGy": None,
                "RelativeStdErrPct": None,
                "ReportFile": str(report_path),
            }
            summary_path = output_dir / "summary.md"

            write_summary_markdown(summary_path, [job], [row], output_dir)

            summary = summary_path.read_text(encoding="utf-8")
            self.assertIn("| n/a | n/a | n/a |", summary)
            self.assertEqual(format_optional(None, ".3f"), "n/a")

    def test_plots_show_models_cuts_and_regions_with_missing_errors(self):
        with tempfile.TemporaryDirectory() as directory:
            output_dir = Path(directory)
            rows = []
            for material in ("G4_WATER", "G4_TISSUE_SOFT_ICRP"):
                for region in range(5):
                    for model, cut, mean, stderr in (
                        ("option4", 0.01, 2e-12, 0.5e-12),
                        ("penelope", 0.1, 0.0, None),
                    ):
                        rows.append({
                            "Material": material,
                            "EMModel": model,
                            "ProductionCutMm": cut,
                            "Region": region,
                            "InnerRadiusMm": region + 1,
                            "OuterRadiusMm": region + 1.07,
                            "MeanDosePerEventGy": mean,
                            "StdErrGy": stderr,
                        })
            csv_path = output_dir / "summary.csv"
            write_summary_csv(csv_path, rows)

            plots = write_region_plots(csv_path, rows, output_dir)
            self.assertEqual([material for material, _ in plots], ["water", "tissue"])
            for _, plot_path in plots:
                self.assertIn("<svg", plot_path.read_text(encoding="utf-8"))
            summary_path = output_dir / "summary.md"
            write_summary_markdown(summary_path, [], [], output_dir, plots)
            summary = summary_path.read_text(encoding="utf-8")
            self.assertIn("![water region doses](dose-regions-water.svg)", summary)
            self.assertIn("![tissue region doses](dose-regions-tissue.svg)", summary)
            self.assertIn("Each region has its own vertical scale", summary)

    def test_plot_failure_is_reported(self):
        row = {
            "Material": "G4_WATER",
            "Region": 0,
            "MeanDosePerEventGy": 1.0,
        }
        with tempfile.TemporaryDirectory() as directory:
            with patch("analysis.run_cut_study.subprocess.run") as run:
                run.return_value.returncode = 1
                run.return_value.stdout = "graphics device error"
                with self.assertRaisesRegex(RuntimeError, "graphics device error"):
                    write_region_plots(Path(directory) / "summary.csv", [row], Path(directory))


if __name__ == "__main__":
    unittest.main()
