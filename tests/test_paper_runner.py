"""Exercise actual kernels plus rejection of incomplete/corrupt trial artifacts."""

import csv
import itertools
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from run_paper_benchmarks import MODULI, PATTERNS, matrix, summarize, validate


def main():
    binary = str(Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory() as temporary:
        directory = Path(temporary)
        for modulus, pattern, workload, boundary, binding in itertools.product(
            MODULI,
            PATTERNS,
            ("serial", "array", "polynomial"),
            ("kernel", "end_to_end"),
            ("constant", "runtime"),
        ):
            case = dict(
                modulus=modulus,
                elements=17,
                repetitions=3,
                pattern=pattern,
                workload=workload,
                boundary=boundary,
                binding=binding,
            )
            command = [binary, "--trials", "6"]
            for key, value in case.items():
                command += ["--" + key, str(value)]
            subprocess.run(command, cwd=directory, check=True, capture_output=True)
            path = directory / "paper_trials.csv"
            rows = validate(path, case, 6)
        original = path.read_bytes()
        path.write_text("schema\n", encoding="utf-8")
        try:
            validate(path, case, 6)
        except ValueError:
            pass
        else:
            raise AssertionError("truncated trial matrix accepted")
        path.write_bytes(original)
        for field, invalid in (
            ("seconds", "nan"),
            ("validation", "failed"),
            ("method", "bogus"),
            ("upper", "-1"),
            ("modulus", "2"),
        ):
            damaged = [dict(row) for row in rows]
            damaged[0][field] = invalid
            with path.open("w", newline="", encoding="utf-8") as handle:
                writer = csv.DictWriter(handle, fieldnames=rows[0].keys())
                writer.writeheader()
                writer.writerows(damaged)
            try:
                validate(path, case, 6)
            except ValueError:
                pass
            else:
                raise AssertionError(f"corruption accepted: {field}")
        assert len(matrix(False, 1024, True)) == 756
        for experiment in matrix(True, 1024, True):
            command = [binary, "--trials", "12"]
            for key, value in experiment.items():
                command += ["--" + key, str(value)]
            subprocess.run(command, cwd=directory, check=True, capture_output=True)
            rows = validate(path, experiment, 12)
            stats = summarize(rows, experiment, "test")
            n = 4 if experiment["boundary"] == "kernel" else 6
            assert len(rows) == 12 * n
            assert (stats["hybrid_median"] is None) == (n == 4)
            assert stats["lkk_median"] >= 0
            for method in {row["method"] for row in rows}:
                positions = [int(row["position"]) for row in rows if row["method"] == method]
                assert sorted(positions) == sorted(list(range(n)) * (12 // n))
        for arguments in (
            ("--profile", "unknown"),
            ("--profile", "lkk", "--trials", "6"),
            ("--pattern", "wide"),
            ("--modulus", "0"),
            ("--trials", "7"),
            ("--modulus", "2147483648"),
            ("--pattern", "bogus"),
            ("--workload", "bogus"),
            ("--elements", "-1"),
        ):
            result = subprocess.run(
                [binary, *arguments], cwd=directory, capture_output=True
            )
            assert result.returncode != 0, arguments
    print("420 baseline and 48 LKK configurations, corruption checks and invalid CLI cases passed.")


if __name__ == "__main__":
    main()
