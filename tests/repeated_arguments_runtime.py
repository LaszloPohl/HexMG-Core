"""Repeated node arguments in numerical and analytic FCI Jacobians.

Run without --analytic against a manually updated baseline too. All cases
use I=(1+.01*u)*u, so small-signal dU/dI = 1/sqrt(1+.04*I).
"""
import argparse
import json
import math
from pathlib import Path
import subprocess
import struct


def input_text(current, arguments, rules):
    derivatives = {'P0': 'D0', 'P2': 'D2'}
    header = ['HEXMG 1.0', '.RAILS=1']
    if rules:
        header += ['.OPTIONAL HEXMG_OPT 1']
        header += [f'FUNCTION_DERIVATIVE K {p} {derivatives[p]}' for p in rules]
        header += ['.END OPTIONAL']
    function = """.FUNCTION K P=3 V=1
_MULC RET P2 0.01
_ADDC RET RET 1
_SUB V0 P1 P0
_MUL RET RET V0
.END FUNCTION K
.FUNCTION D0 P=3 V=0
_MULC RET P2 -0.01
_ADDC RET RET -1
.END FUNCTION D0
.FUNCTION D2 P=3 V=0
_SUB RET P1 P0
_MULC RET RET 0.01
.END FUNCTION D2"""
    extra = 'Y=1 ' if 'Y0' in arguments else ''
    nodes = 'N0 GND N0' if extra else 'N0 GND'
    return '\n'.join(header) + '\n' + function + f"""
.MODEL MAIN SUBCIRCUIT N=1
B FCI {extra}F=K({arguments}) {nodes} 0
I I N0 GND DC0={current} DC={current} AC=1
.END MODEL MAIN
.CREATE CIR MAIN GND=R0
.PROBE P HXIM DEF DOUBLE V 00112233445546778899AABBCCDDEEFF F47AC10B58CC4372A5670E02B2C3D479 CIR
.PROBE P HXIM NODES CIR N0
.RUN CIR DC INITIAL ERR=1e-10
.SAVE HXIM FILE="dc.hxim" P
.RUN CIR AC F=1000
.SAVE HXIM FILE="ac.hxim" P
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--solver', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--analytic', action='store_true')
    args = parser.parse_args()
    exe = args.solver.resolve(strict=True)
    root = args.output.resolve()
    root.mkdir(parents=True, exist_ok=False)
    cases = []
    analytic = [('P0',), ('P2',), ('P0', 'P2')] if args.analytic else []
    for current in (1, 0, -.5, 10, 25):
        d = math.sqrt(1+.04*current)
        for arguments in ('X0 X1 X0', 'X0 X1 Y0'):
            for rules in [(), *analytic]:
                path = root / str(len(cases))
                path.mkdir()
                text = input_text(current, arguments, rules)
                (path/'input.hmg').write_text(text, encoding='ascii')
                p = subprocess.run([exe, 'input.hmg'], cwd=path, capture_output=True,
                                   timeout=20, creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
                (path/'log.txt').write_bytes(p.stdout+p.stderr)
                if p.returncode:
                    raise RuntimeError(f'{path} failed with {p.returncode}')
                dc_data = (path/'dc.hxim').read_bytes()
                ac_data = (path/'ac.hxim').read_bytes()
                assert dc_data[:4] == ac_data[:4] == b'HXIM'
                dc, = struct.unpack('<d', dc_data[80:])
                freq, = struct.unpack('<d', ac_data[8:16])
                re, im = struct.unpack('<2d', ac_data[80:])
                assert freq == 1000 and im == 0
                assert math.isclose(dc, 2*current/(1+d), abs_tol=1.e-9), (path, dc)
                tol = 2.e-10 if len(rules) == 2 else 1.e-6
                assert abs(re-1/d) < tol, (path, re, 1/d)
                cases.append(dict(I=current, args=arguments, analytic=rules, dc=dc, ac=re))
    (root/'values.json').write_text(json.dumps(cases, indent=2)+'\n', encoding='utf-8')
    print(f'{len(cases)} DC and AC pairs PASS')


if __name__ == '__main__':
    main()
