import csv
import json
import math
import subprocess
import sys
import tempfile
import unittest
from itertools import product
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

PROJECT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PROJECT))
sys.path.insert(0, str(PROJECT / "analysis"))

from test_summarize_phantom import write_fixture

from analysis.run_cut_study import (
    DEFAULT_CUTS_MM,
    DEFAULT_MODELS,
    FLUENCE_CSV_FIELDS,
    MATERIALS,
    StudyJob,
    analyze_job,
    format_optional,
    make_plan,
    parse_arguments,
    render_macro,
    run_job,
    write_region_plots,
    write_spectrum_plots,
    write_summary_csv,
    write_summary_markdown,
)


class CutStudyTests(unittest.TestCase):
    def test_default_plan_covers_material_model_cut_matrix(self):
        jobs = make_plan(DEFAULT_MODELS, DEFAULT_CUTS_MM, tuple(MATERIALS))

        self.assertEqual(len(jobs), 24)
        self.assertEqual({job.events for job in jobs}, {10_000_000})
        self.assertEqual({job.height_cm for job in jobs}, {1.0})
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
        self.assertEqual(len({(job.seed1, job.seed2) for job in jobs}), len(jobs))

    def test_seed_pairs_are_reproducible_across_subsets_and_repeats(self):
        jobs = make_plan(DEFAULT_MODELS, DEFAULT_CUTS_MM, tuple(MATERIALS),
                         events_override=100, repeats=2, base_seed=42)
        subset = make_plan(["penelope"], [0.01], ["tissue"], events_override=100,
                           repeats=2, base_seed=42)
        matching = [job for job in jobs if job.material == "tissue"
                    and job.model == "penelope" and job.cut_mm == 0.01]
        self.assertEqual(subset, matching)
        self.assertEqual(len({(job.seed1, job.seed2) for job in jobs}), len(jobs))
        self.assertEqual({job.repeat for job in subset}, {1, 2})
        different_base = make_plan(["penelope"], [0.01], ["tissue"],
                                   events_override=100, base_seed=43)[0]
        self.assertNotEqual(
            (subset[0].seed1, subset[0].seed2),
            (different_base.seed1, different_base.seed2),
        )

    def test_duplicate_seed_pairs_are_rejected(self):
        with patch("analysis.run_cut_study.job_seeds", return_value=(1, 2)):
            with self.assertRaisesRegex(ValueError, "Duplicate random seed pair"):
                make_plan(["option4"], [0.01, 0.1], ["water"])

    def test_height_sweep_and_validation(self):
        jobs = make_plan(["option4"], [0.003], ["tissue"], heights_cm=[0.5, 1, 5])
        self.assertEqual([job.height_cm for job in jobs], [0.5, 1, 5])
        self.assertEqual(len({job.tag for job in jobs}), 3)
        self.assertEqual(len({(job.seed1, job.seed2) for job in jobs}), 3)
        subset = make_plan(["option4"], [0.003], ["tissue"], heights_cm=[5])
        self.assertEqual(jobs[-1], subset[0])
        self.assertEqual(parse_arguments(["--heights-cm", "0.5", "1", "5"]).heights_cm,
                         [0.5, 1, 5])
        for values in (["0.49"], ["10.1"], ["1", "1"], ["nan"]):
            with self.subTest(values=values), self.assertRaises(SystemExit):
                parse_arguments(["--heights-cm", *values])

    def test_macro_override_is_applied_before_initialization(self):
        template_path = PROJECT / "macros" / MATERIALS["water"]["macro"]
        template = template_path.read_text(encoding="utf-8")

        rendered = render_macro(
            template,
            cut_mm=0.01,
            height_cm=0.5,
            tag="cut-study-water-option4-n100-cut-0p01mm",
            seed1=12345,
            seed2=67890,
            events=100,
        )

        self.assertTrue(rendered.startswith("/random/setSeeds 12345 67890\n"))
        self.assertIn("/run/setCut 0.01 mm", rendered)
        self.assertIn("/run/beamOn 100\n", rendered)
        self.assertIn(
            "/sourceLab/output/tag cut-study-water-option4-n100-cut-0p01mm",
            rendered,
        )
        self.assertLess(
            rendered.index("/run/setCut "),
            rendered.index("\n/run/initialize\n"),
        )
        self.assertIn("/sourceLab/geometry/phantomHeight 0.5 cm\n", rendered)
        self.assertNotIn("/control/execute setup-source-geometry.mac", rendered)
        self.assertLess(rendered.index("/sourceLab/geometry/phantomHeight"),
                        rendered.index("\n/run/initialize\n"))
        with self.assertRaisesRegex(ValueError, "must not override"):
            render_macro("/random/setSeeds 1 2\n" + template, cut_mm=0.01, height_cm=0.5,
                         tag="test", seed1=12345, seed2=67890)

    def test_run_job_passes_planned_seeds_to_geant4(self):
        job = make_plan(["option4"], [0.01], ["water"], events_override=100)[0]
        with tempfile.TemporaryDirectory() as directory:
            output_dir = Path(directory)
            root_file = output_dir / "output.root"
            root_file.touch()
            captured = []

            def execute(command, **kwargs):
                self.assertEqual(kwargs["cwd"], PROJECT)
                captured.append(Path(command[-1]).read_text(encoding="utf-8"))
                return SimpleNamespace(returncode=0, stdout=f"Output path: {root_file}\n")

            with patch("analysis.run_cut_study.BUILD_DIR", output_dir):
                with patch("analysis.run_cut_study.subprocess.run", side_effect=execute):
                    result = run_job(job, output_dir, output_dir / "run.log",
                                     threads=2, events_override=100)
            self.assertEqual(result, root_file)
            self.assertTrue(captured[0].startswith(
                f"/random/setSeeds {job.seed1} {job.seed2}\n"
            ))
            self.assertLess(captured[0].index("/random/setSeeds"),
                            captured[0].index("\n/run/initialize\n"))

    def test_summary_handles_undefined_uncertainties(self):
        job = StudyJob(
            material="water",
            model="option4",
            cut_mm=0.01,
            height_cm=1,
            events=1,
            tag="cut-study-water-option4-n1-cut-0p01mm",
            macro=PROJECT / "macros" / MATERIALS["water"]["macro"],
            repeat=1,
            seed1=12345,
            seed2=67890,
        )
        with tempfile.TemporaryDirectory() as directory:
            output_dir = Path(directory)
            report_path = output_dir / "reports" / "report.txt"
            row = {
                "Tag": job.tag,
                "Material": "G4_WATER",
                "EMModel": job.model,
                "ProductionCutMm": job.cut_mm,
                "HeightCm": job.height_cm,
                "Repeat": job.repeat,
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

    def test_analysis_pools_all_quantities_and_rejects_missing_scores(self):
        job = make_plan(["option4"], [0.01], ["water"], events_override=5)[0]
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)
            root = output / "fixture.root"
            report = output / "report.txt"
            write_fixture(root, phantom_material=["G4_WATER"] * 3,
                          quantities=("Dose", "Edep", "TrackL"), include_fluence=True)
            rows, spectra = analyze_job(job, root, report)
            self.assertEqual(len(rows), 6)
            self.assertEqual({row["HeightCm"] for row in rows + spectra}, {1.0})
            whole = next(row for row in rows if row["Region"] == "whole")
            self.assertAlmostEqual(whole["MeanDosePerEventGy"], 6.0)
            self.assertAlmostEqual(whole["MeanEdepPerEventMeV"], 6.0)
            self.assertAlmostEqual(whole["MeanTrackLengthPerEventMm"], 12.0)
            self.assertAlmostEqual(whole["StdErrEdepMeV"], math.sqrt(6.8))
            self.assertAlmostEqual(whole["StdErrTrackLengthMm"], 2 * math.sqrt(6.8))
            self.assertAlmostEqual(whole["TotalEdepMeV"], 30.0)
            self.assertAlmostEqual(whole["TotalTrackLengthMm"], 60.0)
            region = next(row for row in rows if row["Region"] == 0)
            self.assertAlmostEqual(region["MeanPhotonFluencePerEventPerCm2"], 6.0)
            self.assertAlmostEqual(region["MeanElectronFluencePerEventPerCm2"], 12.0)
            self.assertAlmostEqual(region["StdErrPhotonFluencePerCm2"], math.sqrt(6.8))
            self.assertIsNone(whole["MeanPhotonFluencePerEventPerCm2"])
            self.assertEqual(len(spectra), 5 * 2 * 83)
            spectrum = next(row for row in spectra
                            if row["Region"] == 0 and row["Particle"] == "gamma" and row["Bin"] == 1)
            self.assertAlmostEqual(spectrum["MeanFluencePerEventPerCm2"], 6.0)
            self.assertAlmostEqual(spectrum["StdErrPerCm2"], math.sqrt(6.8))
            photon_bins = [value for value in spectra if value["Region"] == 0
                           and value["Particle"] == "gamma" and value["Bin"] >= 0]
            self.assertAlmostEqual(
                sum(value["MeanFluencePerEventPerCm2"] for value in photon_bins),
                region["MeanPhotonFluencePerEventPerCm2"],
            )
            text = report.read_text(encoding="utf-8")
            self.assertIn("Mean energy deposit per event: 6.000000e+00 MeV", text)
            self.assertIn("Mean charged track length per event: 1.200000e+01 mm", text)
            self.assertIn("photon 6.000000e+00", text)
            broken = output / "missing.root"
            write_fixture(broken, phantom_material=["G4_WATER"] * 3,
                          quantities=("Dose", "Edep", "TrackL"),
                          missing_score=("TrackL", 1, 4))
            with self.assertRaisesRegex(ValueError, "missing worker or region TrackL"):
                analyze_job(job, broken, output / "missing-report.txt")
            broken_fluence = output / "missing-fluence.root"
            write_fixture(broken_fluence, phantom_material=["G4_WATER"] * 3,
                          quantities=("Dose", "Edep", "TrackL"), include_fluence=True,
                          missing_fluence=("gamma", 1, 3, 7))
            with self.assertRaisesRegex(ValueError, "missing worker, region, particle, or bin"):
                analyze_job(job, broken_fluence, output / "missing-fluence-report.txt")

    def test_plots_show_models_cuts_and_regions_with_missing_errors(self):
        with tempfile.TemporaryDirectory() as directory:
            output_dir = Path(directory)
            rows = []
            for material, height in product(("G4_WATER", "G4_TISSUE_SOFT_ICRP"), (0.5, 1)):
                for region in range(5):
                    for model, cut, mean, stderr in (
                        ("option4", 0.01, 2e-12, 0.5e-12),
                        ("penelope", 0.1, 0.0, None),
                    ):
                        rows.append({
                            "Material": material,
                            "EMModel": model,
                            "ProductionCutMm": cut,
                            "HeightCm": height,
                            "Region": region,
                            "InnerRadiusMm": region + 1,
                            "OuterRadiusMm": region + 1.07,
                            "MeanDosePerEventGy": mean,
                            "StdErrGy": stderr,
                            "MeanEdepPerEventMeV": mean * 10,
                            "StdErrEdepMeV": stderr * 10 if stderr is not None else None,
                            "MeanTrackLengthPerEventMm": mean * 100,
                            "StdErrTrackLengthMm": stderr * 100 if stderr is not None else None,
                        })
            csv_path = output_dir / "summary.csv"
            write_summary_csv(csv_path, rows)

            plots = write_region_plots(csv_path, rows, output_dir)
            self.assertEqual(len(plots), 12)
            for _, _, _, plot_path in plots:
                self.assertIn("<svg", plot_path.read_text(encoding="utf-8"))
            summary_path = output_dir / "summary.md"
            write_summary_markdown(summary_path, [], [], output_dir, plots)
            summary = summary_path.read_text(encoding="utf-8")
            self.assertIn("![water region doses](dose-regions-water-height-0p5cm.svg)", summary)
            self.assertIn("![tissue region doses](dose-regions-tissue-height-1cm.svg)", summary)
            self.assertIn("![water region energy deposit](edep-regions-water-height-1cm.svg)", summary)
            self.assertIn("![tissue region charged track length](track-length-regions-tissue-height-1cm.svg)", summary)
            self.assertIn("Track length is not particle-specific fluence", summary)
            self.assertIn("Each region has its own vertical scale", summary)

    def test_plot_failure_is_reported(self):
        row = {
            "Material": "G4_WATER",
            "HeightCm": 1,
            "Region": 0,
            "MeanDosePerEventGy": 1.0,
        }
        with tempfile.TemporaryDirectory() as directory:
            with patch("analysis.run_cut_study.subprocess.run") as run:
                run.return_value.returncode = 1
                run.return_value.stdout = "graphics device error"
                with self.assertRaisesRegex(RuntimeError, "graphics device error"):
                    write_region_plots(Path(directory) / "summary.csv", [row], Path(directory))

    def test_spectrum_plots_include_finite_bins_and_separate_runs(self):
        job = make_plan(["option4"], [0.01], ["water"], events_override=5)[0]
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)
            root = output / "fixture.root"
            write_fixture(root, phantom_material=["G4_WATER"] * 3,
                          quantities=("Dose", "Edep", "TrackL"), include_fluence=True)
            _, spectra = analyze_job(job, root, output / "report.txt")
            for row in spectra:
                if row["Region"] == 4:
                    row["MeanFluencePerEventPerCm2"] = 0.0
            second = [dict(row, ProductionCutMm=0.1, Repeat=2) for row in spectra]
            spectra.extend(second)
            spectra.extend(dict(row, HeightCm=0.5) for row in list(spectra))
            csv_path = output / "fluence.csv"
            write_summary_csv(csv_path, spectra, FLUENCE_CSV_FIELDS)

            plots = write_spectrum_plots(csv_path, spectra, output)
            self.assertEqual([(material, model, particle, height)
                              for material, model, particle, height, _ in plots],
                             [("water", "option4", particle, height)
                              for particle in ("photon", "electron") for height in (0.5, 1)])
            for _, _, _, _, plot_path in plots:
                self.assertIn("<svg", plot_path.read_text(encoding="utf-8"))
            summary_path = output / "summary.md"
            write_summary_markdown(summary_path, [], [], output, spectrum_plots=plots)
            summary = summary_path.read_text(encoding="utf-8")
            self.assertIn("fluence-spectrum-water-option4-photon-height-1cm.svg", summary)
            self.assertIn("fluence-spectrum-water-option4-electron-height-1cm.svg", summary)
            self.assertIn("underflow and overflow are excluded", summary)
            self.assertIn("independent repeats", summary)

    def test_spectrum_plot_rejects_invalid_finite_bin(self):
        job = make_plan(["option4"], [0.01], ["water"], events_override=5)[0]
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)
            root = output / "fixture.root"
            write_fixture(root, phantom_material=["G4_WATER"] * 3,
                          quantities=("Dose", "Edep", "TrackL"), include_fluence=True)
            _, spectra = analyze_job(job, root, output / "report.txt")
            row = next(row for row in spectra if row["Particle"] == "gamma" and row["Bin"] == 1)
            row["MeanFluencePerEventPerCm2"] = -1
            csv_path = output / "fluence.csv"
            write_summary_csv(csv_path, spectra, FLUENCE_CSV_FIELDS)
            with self.assertRaisesRegex(RuntimeError, "Invalid finite-bin fluence spectrum"):
                write_spectrum_plots(csv_path, spectra, output)

    def test_spectrum_plot_uses_bin_width_and_excludes_unbounded_bins(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)
            csv_path = output / "fluence.csv"
            captured = output / "segments.csv"
            rows = []
            for bin_id, low, high, mean in (
                (-1, 0, None, 1000), (0, 0, 1, 1000),
                (1, 1, 2, 2), (2, 2, 4, 8), (3, 4, 8, 0),
                (81, 8, None, 1000),
            ):
                rows.append({
                    "Material": "G4_WATER", "EMModel": "option4", "ProductionCutMm": 0.01,
                    "HeightCm": 1,
                    "Repeat": 1, "Region": 0, "Particle": "gamma", "Bin": bin_id,
                    "LowerEnergyKeV": low, "UpperEnergyKeV": high,
                    "MeanFluencePerEventPerCm2": mean,
                })
            rows.extend(dict(row, HeightCm=0.5, MeanFluencePerEventPerCm2=
                             row["MeanFluencePerEventPerCm2"] * 5) for row in list(rows))
            write_summary_csv(csv_path, rows, FLUENCE_CSV_FIELDS)
            args = [str(csv_path), "G4_WATER", "option4", "gamma", str(output / "spectrum.svg"), "1"]
            script = PROJECT / "analysis" / "plot_fluence_spectrum.R"
            expression = (
                f"commandArgs <- function(...) c({', '.join(json.dumps(arg) for arg in args)}); "
                "segments <- function(x0, y0, x1, y1, ...) { "
                f"write.table(data.frame(x0, y0, x1, y1), {json.dumps(str(captured))}, "
                'sep=",", row.names=FALSE, col.names=FALSE, append=TRUE); '
                "graphics::segments(x0, y0, x1, y1, ...) }; "
                f"source({json.dumps(str(script))})"
            )
            subprocess.run(["Rscript", "-e", expression], check=True, capture_output=True, text=True)
            with captured.open(newline="", encoding="utf-8") as file:
                segments = [[float(value) for value in row] for row in csv.reader(file)]
            self.assertEqual(segments, [[1.0, 2.0, 2.0, 2.0], [2.0, 4.0, 4.0, 4.0]])
            result = subprocess.run(["Rscript", str(script), *args[:-1]],
                                    capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("Select a single height", result.stderr)


if __name__ == "__main__":
    unittest.main()
