"""Exercise physical convergence, not just success status or net current."""
import argparse
import math
import re
import struct
import subprocess
from pathlib import Path


def pair(leak=1.e-5, scale=1., command='DC INITIAL', limit=None, no_return=False, drive=1.):
    """Odd excitation is invisible on the one-node coarse grid."""
    text = ['HEXMG 1.0', '.RAILS=1']
    if limit is not None:
        text += ['.OPTIONAL HEXMG_OPT 1', f'MAX_ITERATIONS {limit}', '.END OPTIONAL']
    text += ['.MODEL LO SUBCIRCUIT N=1', f'G0 G N0 GND {leak * scale:.17g}',
             '.END MODEL LO', '.CREATE COARSE LO GND=R0',
             '.MODEL HI SUBCIRCUIT N=2',
             f'GL G N0 N1 {scale:.17g}']
    if not no_return:
        text.extend(f'G{i} G N{i} GND {leak * scale:.17g}' for i in [0, 1])
    current = drive * scale
    text += [f'I0 I N0 GND DC={current:.17g} DC0={current:.17g}']
    if not no_return:
        text += [f'I1 I N1 GND DC={-current:.17g} DC0={-current:.17g}']
    text += ['.END MODEL HI', '.CREATE FINE HI GND=R0',
             '.MULTIGRID MG', '.LEVEL 1 COARSE=COARSE FINE=FINE',
             '.GLOBALRESTRICTION N0', 'SRC N0 0.5', 'SRC N1 0.5', '.END GLOBALRESTRICTION N0',
             '.GLOBALPROLONGATION N0', 'SRC N0 1', '.END GLOBALPROLONGATION N0',
             '.GLOBALPROLONGATION N1', 'SRC N0 1', '.END GLOBALPROLONGATION N1',
             '.END LEVEL 1', '.END MULTIGRID MG',
             '.PROBE P HXIM DEF DOUBLE V 00112233445546778899AABBCCDDEEFF F47AC10B58CC4372A5670E02B2C3D479 FINE',
             '.PROBE P HXIM NODES FINE N0 N1',
             '.RUN MG ' + command, '.SAVE HXIM FILE="pair.hxim" P', '.END', '']
    return '\n'.join(text)


def iteration_law(command='DC INITIAL'):
    f = """.FUNCTION COND P=2 V=2
_C_CURR_ITER V0
_COPY V1 0
_JEQ INITIAL: V0 V1
_SUB RET P1 P0
_RETURN
INITIAL: _SUB RET P1 P0
_MULC RET RET 2
.END FUNCTION COND
"""
    s = pair(leak=1.,command=command)
    return s.replace('.MODEL LO', f+'.MODEL LO').replace('GL G N0 N1 1','GL FCI F=COND(X0 X1) N0 N1 0')


def run(exe, root, name, data, failure=None):
    out = root / name
    out.mkdir()
    (out / 'pair.hmg').write_text(data, encoding='ascii')
    p = subprocess.run([exe, 'pair.hmg'], cwd=out, capture_output=True, timeout=30)
    log = (p.stdout + p.stderr).decode('latin1')
    (out / 'run.log').write_bytes(p.stdout + p.stderr)
    saved = out / 'pair.hxim'
    if failure:
        if not p.returncode or failure not in log or saved.exists():
            raise AssertionError((name, p.returncode, log[-500:]))
        return
    if p.returncode or not saved.exists():
        raise AssertionError((name, p.returncode, log[-500:]))
    raw = saved.read_bytes()
    if raw[:4] != b'HXIM':
        raise ValueError('bad HXIM')
    return struct.unpack('<dd', raw[80:]), log


def check(exe, root, manual=False, previous=False):
    root.mkdir(exist_ok=False, parents=True)
    count = 0
    worst = 0.
    for j, scale in enumerate((1., 1.e-15, 1.e-6, 1.e6, 1.e15)):
        for k, leak in enumerate((1.e-5, 1.e-3, 1., 2.)):
            u, log = run(exe, root, f'p{j}_{k}', pair(leak, scale))
            exact = 1. / (2. + leak)
            # Divide the terminal equations by scale. The opposite nodal
            # defects can cancel in the global sum for *any* antisymmetric u.
            balance = max(abs(1 - (u[0] - u[1]) - leak * u[0]),
                          abs(-1 - (u[1] - u[0]) - leak * u[1]))
            if previous:
                print(f'old: u0={u[0]:.15g} u1={u[1]:.15g} exact={exact:.15g} imbalance={balance:.12g}')
                return
            err = max(abs(u[0]-exact), abs(u[1]+exact))
            if not (math.isfinite(err) and err <= 2.e-9 and balance <= 3.e-9):
                raise AssertionError((j,k,u,err,balance))
            worst = max(worst, balance)
            count += 1
    # Keep conductances fixed and scale only the currents. Even the
    # smallest case must not be hidden by an absolute state allowance.
    for j, drive in enumerate((1.e-6, 1.e-12, 1.e-16, 1.e-19)):
        u, log = run(exe, root, f'drive{j}', pair(drive=drive))
        err = max(abs(u[0]*2.00001/drive-1.), abs(u[1]*2.00001/drive+1.))
        if not err <= 3.e-9:
            raise AssertionError((drive, u, err))
        count += 1
    # The third node has an independent 1 V response in the SAME fine grid.
    # Only a prescribed reference rail is shared with the other two nodes.
    for j, drive in enumerate((1., 1.e-10, 1.e-14, 1.e-19)):
        mixed = pair(drive=drive).replace('SUBCIRCUIT N=2', 'SUBCIRCUIT N=3')
        mixed = mixed.replace('.END MODEL HI', 'G2 G N2 GND 1\nI2 I N2 GND DC=1 DC0=1\n.END MODEL HI')
        u, txt = run(exe, root, f'mixed{j}', mixed)
        err = max(abs(u[0]*2.00001/drive-1.), abs(u[1]*2.00001/drive+1.))
        if not err <= 3.e-9:
            raise AssertionError(('mixed', drive, u, err))
        count += 1
    # The automatic limit must be effective, even when the algebraic
    # sum of the two nodal errors is zero throughout the solve.
    steps = []
    actual = []
    for j, tolerance in enumerate((1.e-3, 1.e-7, 1.e-12)):
        u, txt = run(exe, root, f'err{j}', pair(command=f'DC INITIAL ERR={tolerance}'))
        steps.append(int(re.search(r'cycles=(\d+)', txt)[1]))
        actual.append(abs(u[0]-1./2.00001))
        if not (actual[-1] <= tolerance):
            raise AssertionError((j, actual[-1]))
        count += 1
    if not (steps[0] < steps[1] < steps[2] and actual[0] > actual[1] > actual[2]):
        raise AssertionError((steps, actual))
    for j, cmd in enumerate(('ITER','ITERS=3')):
        u, log = run(exe, root, f'fixed{j}', pair(command=f'DC INITIAL {cmd}'))
        if f'cycles={1+2*j} ' not in log or 'fixed count, not converged' not in log:
            raise AssertionError((cmd, log))
        count += 1
    for j, cmd in enumerate(('AC F=1', 'TIMESTEP DT=0.1', 'TIMECONST')):
        run(exe, root, f'mode{j}', pair(command=cmd), failure='supports DC only')
        count += 1
    for j, err in enumerate(('0','-0.1')):
        run(exe, root, f'invalid{j}', pair(command=f'DC INITIAL ERR={err}'), failure='ERR must be')
        count += 1
    # A branch with double conductance just for initialization would
    # incorrectly converge to +/-1/5 if the iteration index stayed zero.
    u, log = run(exe, root, 'startup', iteration_law())
    if not (abs(u[0]-1./3.) < 2.e-9 and abs(u[1]+1./3.) < 2.e-9):
        raise AssertionError(('startup', u))
    count += 1
    # Even a zero solution must pass two consecutive cycles. Explicit
    # fixed counts, checked above, retain their requested length.
    _, log = run(exe, root, 'confirm', pair(drive=0.))
    if 'cycles=2 ' not in log:
        raise AssertionError(log)
    count += 1
    if not manual:
        run(exe, root, 'budget', pair(limit=1), failure='Did not converge in 1 V-cycle')
        count += 1
    run(exe, root, 'unbalanced', pair(no_return=True), failure='Did not converge')
    count += 1
    print(f'PASS {count} cases. Worst |local defect| / excitation {worst:.4g}. Cycles: {steps}')


if __name__ == '__main__':
    cli = argparse.ArgumentParser()
    cli.add_argument('--solver', type=Path, required=True)
    cli.add_argument('--output', type=Path, required=True)
    cli.add_argument('--manual', action='store_true')
    cli.add_argument('--previous', action='store_true')
    args = cli.parse_args()
    check(args.solver.resolve(strict=True), args.output.resolve(), args.manual, args.previous)
