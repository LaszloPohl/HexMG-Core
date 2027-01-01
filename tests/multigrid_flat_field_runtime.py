"""Flat nonlinear DC relaxation, two physical fields and a repeated solve."""
import argparse
from pathlib import Path
import struct
import subprocess


def deck(levels, voltage, slope):
    # T=1 K and V=voltage. The FCID dissipates its power on a single node.
    g = 1.0 + slope
    lines = ['HEXMG 1.0', '.RAILS=1 R0=0',
             '.OPTIONAL HEXMG_OPT 1', 'CONVERGENCE FIELD 0 1e-10 1e-25',
             f'FIELD_NODE C{levels-1} N1 ELECTRIC 0', '.END OPTIONAL',
             '.FUNCTION FLOW P=3 V=1', f'_MULC V0 P2 {slope}', '_ADDC V0 V0 1',
             '_SUB RET P1 P0', '_MUL RET RET V0', '.END FUNCTION FLOW']
    for i in range(levels):
        lines += [f'.MODEL M{i} SUBCIRCUIT N=2',
                  'E FCID F=FLOW(X0 X1 X2) N1 R0 N0 N0 1 0',
                  f'T G N0 R0 {voltage**2*g}',
                  f'I I N1 R0 DC0={voltage*g} DC={voltage*g}',
                  f'.END MODEL M{i}', f'.CREATE C{i} M{i} GND=R0']
    lines += ['.RUN C0 DC INITIAL ERR=1e-5', '.MULTIGRID MG']
    for i in range(1,levels):
        lines += [f'.LEVEL {i} COARSE=C{i-1} FINE=C{i}']
        for field in ('N0','N1'):
            for mode in ('RESTRICTION','PROLONGATION'):
                lines += [f'.GLOBAL{mode} {field}',f'SRC {field} 1',f'.END GLOBAL{mode} {field}']
        lines += [f'.END LEVEL {i}']
    lines += ['.END MULTIGRID MG',
              f'.PROBE P HXIM DEF DOUBLE V 00112233445546778899AABBCCDDEEFF F47AC10B58CC4372A5670E02B2C3D479 C{levels-1}',
              f'.PROBE P HXIM NODES C{levels-1} N0 N1']
    for name in ('initial','repeat','direct'):
        run = 'MG' if name != 'direct' else f'C{levels-1}'
        lines += [f'.RUN {run} DC INITIAL ERR=1e-8', f'.SAVE HXIM FILE="{name}.hxim" P']
    return '\n'.join(lines+['.END',''])


def check(exe, root):
    checks = 0
    for levels in (2,3):
        for v in (0.25,2.,-4.):
            for slope in (0.125,-0.0625):
                folder = root / f'{levels}-{v}-{slope}'
                folder.mkdir(parents=True)
                (folder/'input.hmg').write_text(deck(levels,v,slope), encoding='ascii')
                done = subprocess.run([exe,'input.hmg'],cwd=folder,timeout=20,capture_output=True)
                log = done.stdout + done.stderr
                (folder/'test.log').write_bytes(log)
                if done.returncode or log.count(b'Multigrid DC: cycles=') != 2:
                    raise RuntimeError(f'{folder}: {log[-750:]}')
                for name in ('initial','repeat','direct'):
                    data = (folder/f'{name}.hxim').read_bytes()
                    assert data[:4] == b'HXIM'
                    temp,volts = struct.unpack('<dd',data[80:])
                    assert abs(temp-1.) < 1.e-8 and abs(volts-v) < 1.e-8, (folder,name,temp,volts)
                    checks += 2
    print(f'PASS {checks} DC values')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--solver', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    check(args.solver.resolve(strict=True),args.output.resolve())
