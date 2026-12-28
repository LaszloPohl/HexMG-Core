"""Check the real reader, two/three-level FAS, repeat runs and a DC solve after FAS."""
import argparse
from pathlib import Path
import math
import struct
import subprocess


def deck(levels, transfer, nonlinear, variable):
    rows = ['HEXMG 1.0', '.RAILS=1',
            '.FUNCTION LAW P=2 V=1', '_SUB V0 P1 P0',
            '_MULC RET P0 0.125', '_ADDC RET RET 1', '_MUL RET RET V0',
            '.END FUNCTION LAW']
    # Node T_i transfers heat to X through 1 W/K and to 0 through
    # (1 + beta*T_i) W/K. G_sink = 3. Manufacture X=1 and sum(T_i)=6.
    target = [1., 1., 2., 3.] if variable else [1., 2., 2., 2.]
    for j, t in enumerate(target[1:]):
        q = t - 1 + t*(1 + (.125 if nonlinear else 0)*t)
        rows += [f'.MODEL M{j} SUBCIRCUIT X=1 N=1',
                 'GX G N0 X0 1',
                 'G0 FCI F=LAW(X0 X1) N0 GND 0' if nonlinear else 'G0 G N0 GND 1',
                 f'I I N0 GND DC0={q} DC={q}', f'.END MODEL M{j}']
    for i in range(levels):
        rows += [f'.MODEL L{i} SUBCIRCUIT N=1',
                 'A MODEL M0 N0', 'B MODEL M1 N0', 'C MODEL M2 N0',
                 f'G G N0 GND {3 + (levels-1-i)}',
                 f'.END MODEL L{i}', f'.CREATE C{i} L{i} GND=R0']
    if transfer != 'direct':
        rows.append('.MULTIGRID MG')
        if transfer == 'local':
            for side in ['RESTRICTION', 'PROLONGATION']:
                rows.append(f'.LOCAL{side}TYPE M{side[0]}')
                for i in range(3):
                    rows.extend([f'.DESTNODE {i}.N0', f'SRC {i}.N0 0.75', f'DEST {i}.X0 0.25'])
                rows.append(f'.END LOCAL{side}TYPE M{side[0]}')
        for i in range(1, levels):
            rows.extend([f'.LEVEL {i} COARSE=C{i-1} FINE=C{i}',
                         '.GLOBALRESTRICTION N0', 'SRC N0 1', '.END GLOBALRESTRICTION N0',
                         '.GLOBALPROLONGATION N0', 'SRC N0 1', '.END GLOBALPROLONGATION N0',
                         '.COMPONENTGROUP ' + ('COPY' if transfer == 'copy' else 'MR MP'),
                         'FINE A B C', 'COARSE A B C', '.END COMPONENTGROUP', f'.END LEVEL {i}'])
        rows.append('.END MULTIGRID MG')
    ref = f'C{levels-1}'
    rows += [f'.PROBE P HXIM DEF DOUBLE V 00112233445546778899AABBCCDDEEFF F47AC10B58CC4372A5670E02B2C3D479 {ref}',
             f'.PROBE P HXIM NODES {ref} N0 A.N0 B.N0 C.N0']
    results = []
    if transfer != 'direct':
        for name in ['first', 'repeat']:
            rows += ['.RUN MG DC INITIAL', f'.SAVE HXIM FILE="{name}.hxim" P']
            results.append(name)
    rows += [f'.RUN {ref} DC INITIAL ERR=1e-10', '.SAVE HXIM FILE="direct.hxim" P', '.END', '']
    return '\n'.join(rows), results + ['direct'], target


def check(exe, root):
    root.mkdir(parents=True, exist_ok=False)
    count = 0
    worst = 0.
    for levels in [2, 3]:
        for variable in [False, True]:
            for nonlinear in [False, True]:
                for kind in ['direct', 'copy', 'local']:
                    text, names, expected = deck(levels, kind, nonlinear, variable)
                    folder = root / f'{levels}-{variable}-{nonlinear}-{kind}'
                    folder.mkdir()
                    (folder/'input.hmg').write_text(text, encoding='ascii')
                    p = subprocess.run([exe, 'input.hmg'], cwd=folder, capture_output=True, timeout=30)
                    (folder/'run.log').write_bytes(p.stdout + p.stderr)
                    if p.returncode:
                        raise RuntimeError(f'{folder}: solver returned {p.returncode}')
                    for name in names:
                        data = (folder/f'{name}.hxim').read_bytes()
                        if data[:4] != b'HXIM':
                            raise RuntimeError(f'{folder}/{name}: invalid HXIM')
                        got = struct.unpack('<4d', data[80:])
                        for actual, ref in zip(got, expected):
                            count += 1
                            if not math.isfinite(actual) or abs(actual-ref) > 1.e-8:
                                raise RuntimeError(f'{folder}/{name}: {got} != {expected}')
                            worst = max(worst, abs(actual-ref))
    print(f'PASS {count} DC checks, max deviation {worst:.3g}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--solver', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    check(args.solver.resolve(strict=True), args.output.resolve())
