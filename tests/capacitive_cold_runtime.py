"""Cold variable-capacitance subcircuits must produce a valid zero DC matrix."""
import argparse
import math
from pathlib import Path
import struct
import subprocess as sp

def step(previous, dt):
    # Four equal cubes. The same temperature solves all four cell balances.
    radiation = 5.670374419e-8 / (1 / .8 + 1 / .6 - 1)
    lo, hi = 25., 100.
    for _ in range(60):
        t = (lo + hi) / 2
        k = 2 + .02*t
        a, b = 25., t
        for _ in range(52):
            wall = (a+b)/2
            q = 1e-6 * (10*(wall-25) + radiation*((wall+273.15)**4 - 298.15**4))
            if .002*k*(t-wall) > q:
                a = wall
            else:
                b = wall
        power = .0045/(1+.01*(t-25))
        if .001*(1+.001*(t-25))*(t-previous)/dt + .004*k*(t-wall) > power:
            hi = t
        else:
            lo = t
    return (lo+hi)/2

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--solver', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--repeats', type=int, default=32)
    args = parser.parse_args()
    exe = args.solver.resolve(strict=True)
    args.output.mkdir(parents=True, exist_ok=False)
    data = (Path(__file__).parent/'fixtures/capacitive_cold.hmg').read_bytes()
    target = []
    previous_time, t = 0., 25.
    for i in range(7):
        time = min(2., .1*10**(i/4))
        t = step(t,time-previous_time)
        previous_time = time
        target.append(t-25.)
    failures = 0
    worst = 0.
    for i in range(args.repeats):
        folder = args.output/str(i)
        folder.mkdir()
        (folder/'input.hmg').write_bytes(data)
        with (folder/'solver.log').open('wb') as log:
            run = sp.run([exe,'input.hmg'],cwd=folder,stdout=log,stderr=sp.STDOUT,timeout=20,
                         creationflags=getattr(sp,'CREATE_NO_WINDOW',0))
        if run.returncode:
            failures += 1
            continue
        for j, expected in enumerate(target):
            raw = (folder/f'result_{j}.hxim').read_bytes()
            if raw[:5]!=b'HXIM\x01' or len(raw)!=80+4*56:
                raise ValueError(f'Unexpected image {i}/{j}')
            values = struct.unpack_from('<56f',raw,80)
            for cell in range(4):
                v = values[7*cell]
                rise = values[28+7*cell]
                if not math.isclose(v,.75 if cell%2==0 else 2.25,abs_tol=1e-6) or not math.isclose(rise,expected,abs_tol=1e-6):
                    raise ValueError((i,j,cell,v,rise,expected))
                worst = max(worst,abs(rise-expected))
    print(f'{args.repeats-failures}/{args.repeats} cold starts, max temperature error {worst:.4g} K')
    return int(bool(failures) or args.repeats<=0)

if __name__ == '__main__':
    raise SystemExit(main())
