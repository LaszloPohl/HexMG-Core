"""Check the HMG _SIGN instruction with the solver's public netlist interface."""
import argparse
from pathlib import Path
import subprocess


def check(solver, directory, precision):
    directory.mkdir(parents=True, exist_ok=False)
    # A threshold would accidentally erase the sign of small nonzero values.
    inputs = ["-1", "-1e-25", "-0", "0", "1e-25", "1"]
    expected = [-1, -1, 0, 0, 1, 1]
    lines = [
        "HEXMG 1.0", ".OPTIONAL HEXMG_OPT 1",
        "REDUCTION_PRECISION LEVEL0 " + precision, ".END OPTIONAL",
        ".FUNCTION DIRECT P=1 V=1", "_SIGN RET P0", ".END FUNCTION DIRECT",
        ".FUNCTION INPLACE P=1 V=1", "_ADDC V0 P0 0", "_SIGN V0 V0",
        "_ADDC RET V0 0", ".END FUNCTION INPLACE",
        ".MODEL TEST SUBCIRCUIT N=12",
    ]
    nodes = []
    for function in ("DIRECT", "INPLACE"):
        for value in inputs:
            k = len(nodes)
            nodes.append(f"N{k}")
            lines += [f"I{k} FCI P=1 F={function}(P1) N{k} GND 0 {value}",
                      f"R{k} R N{k} GND 1"]
    lines += [".END MODEL TEST", ".CREATE MAIN TEST GND=R0",
              ".PROBE U V MAIN " + " ".join(nodes), ".RUN MAIN DC ERR=1e-10",
              '.SAVE RAW FILE="sign.res" U', ".END"]
    (directory / "sign.hmg").write_text("\n".join(lines) + "\n", encoding="ascii")
    subprocess.run([solver, "sign.hmg"], cwd=directory, check=True, timeout=15,
                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    result = list(map(float, (directory / "sign.res").read_text().split()))
    if result != expected * 2:
        raise AssertionError(f"{precision}: expected {expected * 2}, got {result}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--solver", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    for mode in ("EXTENDED", "DOUBLE", "AUTO"):
        check(args.solver.resolve(strict=True), args.output / mode, mode)
    print("PASS 36 _SIGN values, including in-place calls and both signed zeros")
