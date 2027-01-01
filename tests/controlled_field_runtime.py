"""A small voltage drop at a large offset, with optional monitor and Joule heat."""
import argparse
import math
from pathlib import Path
import struct
import subprocess


def deck(kind, fraction, reference, reverse, drive):
    monitor = 'M' in kind
    heat = kind.endswith('D')
    terminals = 'R1 N0' if reverse else 'N0 R1'
    ports = terminals + (' N1' if monitor else '') + (' N2 N3' if heat else '')
    params = ('0.375 ' if heat else '') + format(1e9*fraction, '.17g')
    lines = [
        'HEXMG 1.0', '.OPTIONAL HEXMG_OPT 1', 'CONVERGENCE FIELD 0 1e-8 1e-24',
        'FIELD_NODE C N2 THERMAL 0', 'FIELD_NODE C N3 THERMAL 0',
        'MAX_ITERATIONS 24', '.END OPTIONAL', f'.RAILS=2 R0=0 R1={reference}',
        '.FUNCTION LAW P=2 V=1', '_SUB V0 P0 P1',
        f'_MULC RET V0 {-1e9*(1-fraction):.17g}', '.END FUNCTION LAW',
        '.MODEL M SUBCIRCUIT N=4',
        f'D {kind} F=LAW(X0 X1) {ports} {params}',
        f'IS I N0 GND DC={drive} DC0={drive}',
        'H1 G N2 GND 0.125', 'H2 G N3 GND 0.25',
    ]
    if not monitor:
        lines.append('L G N1 GND 1')
    lines.extend([
        '.END MODEL M', '.CREATE C M GND=R0',
        '.PROBE P HXIM DEF DOUBLE V 00112233445546778899AABBCCDDEEFF F47AC10B58CC4372A5670E02B2C3D479 C',
        '.PROBE P HXIM NODES C N0 N1 N2 N3', '.RUN C DC INITIAL ERR=1e-8',
        '.SAVE HXIM FILE="state.hxim" P', '.END', ''
    ])
    return '\n'.join(lines).encode('ascii')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--solver', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    exe = args.solver.resolve(strict=True)
    fails = []
    count = 0
    for kind in ('FCI', 'FCIM', 'FCID', 'FCIMD'):
        for fraction in (0., .25, 1.):
            for reference in (0, 75):
                for reverse in (False, True):
                    for drive in (0.016, -0.017):
                        name = f'{kind}_{fraction}_{reference}_{int(reverse)}_{drive}'
                        dest = args.output / name
                        dest.mkdir(parents=True, exist_ok=False)
                        (dest/'test.hmg').write_bytes(deck(kind, fraction, reference, reverse, drive))
                        p = subprocess.run([exe, 'test.hmg'], cwd=dest, stdout=subprocess.PIPE,
                                           stderr=subprocess.STDOUT, timeout=15)
                        (dest/'out.log').write_bytes(p.stdout)
                        count += 1
                        if p.returncode or b'confirmations=2' not in p.stdout:
                            fails.append((name, p.stdout[-180:]))
                            continue
                        x = struct.unpack('<4d', (dest/'state.hxim').read_bytes()[80:])
                        power = drive**2/1e9 if kind.endswith('D') else 0.
                        current = (-drive if reverse else drive) if 'M' in kind else 0.
                        exact = [reference+drive/1e9, current, power*.375/.125, power*.625/.25]
                        if any(not math.isclose(a, b, rel_tol=1.e-8, abs_tol=1e-25) for a,b in zip(x,exact)):
                            fails.append((name, x, exact))
    print(count, 'runs, failures:', len(fails))
    for f in fails[:3]:
        print(f)
    if fails:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
