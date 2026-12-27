"""Exercise solveDC with different coarse/fine conductances and nested models."""
import argparse
from pathlib import Path
import subprocess


def mg_deck(conductances=(2, 1), nested=False):
    lines = ['HEXMG 1.0', '.RAILS=1']
    for i, g in enumerate(conductances):
        if nested:
            lines += [f'.MODEL child{i} SUBCIRCUIT X=1', f'G1 G X0 GND {g}',
                      f'.END MODEL child{i}']
        lines += [f'.MODEL m{i} SUBCIRCUIT N=1',
                  f'SUB MODEL child{i} N0' if nested else f'G1 G N0 GND {g}',
                  'I1 I N0 GND DC0=1 DC=1', f'.END MODEL m{i}',
                  f'.CREATE grid{i} m{i} GND=R0']
    lines += ['.MULTIGRID mg']
    for i in range(1, len(conductances)):
        lines += [f'.LEVEL {i} COARSE=grid{i-1} FINE=grid{i}',
                  '.GLOBALRESTRICTION N0', 'SRC N0 1', '.END GLOBALRESTRICTION N0',
                  '.GLOBALPROLONGATION N0', 'SRC N0 1', '.END GLOBALPROLONGATION N0',
                  f'.END LEVEL {i}']
    return lines + ['.END MULTIGRID mg']

def check(exe, root):
    root.mkdir(parents=True, exist_ok=False)
    for i, levels in enumerate(((2, 1), (3, 2, 1), (2, 1, 4))):
        for nested in (False, True):
            folder = root/f'case-{i}-{nested}'
            folder.mkdir()
            lines = mg_deck(levels, nested) + [
                f'.PROBE U V grid{len(levels)-1} N0', '.RUN mg DC INITIAL ERR=1e-10',
                '.SAVE RAW FILE="data.res" U', '.END', '']
            (folder/'case.hmg').write_text('\n'.join(lines), encoding='ascii')
            result = subprocess.run([str(exe), 'case.hmg'], cwd=folder, capture_output=True, timeout=15)
            assert result.returncode == 0, (folder, result.stderr)
            assert float((folder/'data.res').read_text()) == 1 / levels[-1], folder
    print('PASS 6 multigrid circuits')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--solver', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    check(args.solver.resolve(strict=True), args.output.resolve())
