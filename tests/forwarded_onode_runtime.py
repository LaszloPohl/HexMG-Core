"""Exercise nested observed outputs through the normal solver CLI."""
import math
from pathlib import Path
import subprocess
import sys
import tempfile

MODEL = """HEXMG 1.0
.MODEL LEAF SUBCIRCUIT X=1 O=1
RT R X0 O0 1k
RB R O0 GND 1k
.END MODEL LEAF
.MODEL READER SUBCIRCUIT X=1 A=1
RR R X0 GND 1G
.END MODEL READER
.MODEL WRAP SUBCIRCUIT X=1 O=3
LOCAL0 R X0 O0 1k
GROUND0 R O0 GND 3k
D MODEL LEAF X0 O1
LOCAL2 R X0 O2 3k
GROUND2 R O2 GND 1k
.END MODEL WRAP
.MODEL OUTER SUBCIRCUIT X=1 O=1 B=2
W MODEL WRAP X0 B0 O0 B1
S MODEL READER X0 O0
.END MODEL OUTER
.MODEL TOP SUBCIRCUIT N=1 B=1
GEN V N0 GND 0 10 2 0 1G
M MODEL OUTER N0 B0
.END MODEL TOP
.CREATE MAIN TOP GND=R0
.PROBE U V MAIN B0 M.O0 M.W.O1 M.W.D.O0 M.B0 M.B1 M.S.A0
.RUN MAIN DC ITER
.SAVE RAW FILE="dc.res" U
.RUN MAIN AC F=1000
.SAVE RAW FILE="ac.res" U
.RUN MAIN TIMESTEP DT=1u ITER
.SAVE RAW FILE="time.res" U
.END
"""


def run(exe, model, directory):
    (directory / "case.hmg").write_text(model, encoding="ascii")
    return subprocess.run([exe, "case.hmg"], cwd=directory, capture_output=True,
                          text=True, errors="replace", timeout=20)


def check_values(path, expected):
    numbers = list(map(float, path.read_text().split()))
    assert len(numbers) == len(expected), (path, numbers)
    for value, reference in zip(numbers, expected):
        assert math.isclose(value, reference, rel_tol=1e-7, abs_tol=1e-12), (path, numbers)


def check(exe):
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(tmp)
        result = run(exe, MODEL, directory)
        assert result.returncode == 0, (result.stdout, result.stderr)
        dc = [5, 5, 5, 5, 7.5, 2.5, 5]
        check_values(directory / "dc.res", dc)
        check_values(directory / "time.res", [1e-6, 1e-6, *dc])
        check_values(directory / "ac.res", [1000, 1, 0, 1, 0, 1, 0, 1, 0, 1.5, 0, 0.5, 0, 1, 0])
        for bad, message in [
            (MODEL.replace("X=1 O=3", "X=1 A=1 O=3").replace("LEAF X0 O1", "LEAF X0 A0"), "output O node cannot drive input A"),
            (MODEL.replace("D MODEL LEAF X0 O1", "D MODEL LEAF X0 O1\nE MODEL LEAF X0 O1"), "Multiple writers"),
            (MODEL.replace("R X0 O0 1k\nGROUND0", "R X0 O1 1k\nGROUND0"), "X or Y node connected to forwarded O"),
        ]:
            result = run(exe, bad, directory)
            assert result.returncode and message in result.stdout + result.stderr, (result.stdout, result.stderr)
    print("PASS nested O forwarding, mixed outputs, DC/time/AC and invalid connections")


if __name__ == "__main__":
    check(Path(sys.argv[1]).resolve())
