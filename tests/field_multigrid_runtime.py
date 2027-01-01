"""Independent nodal and differential targets on multigrid's finest circuit."""
import argparse
from pathlib import Path
import math
import re
from multigrid_convergence_runtime import pair, run, iteration_law


def options(text, ref=0., probe='FIELD_PROBE FINE N0 N1 0', balance=1.e-8, absolute=1.e-25):
    if ref:
        text = text.replace('.RAILS=1', f'.RAILS=2 R1={ref}').replace('GND=R0', 'GND=R1')
    directives = ['.OPTIONAL HEXMG_OPT 1', f'CONVERGENCE FIELD {ref} {balance} {absolute}',
                  probe, '.END OPTIONAL', '.MODEL LO']
    return text.replace('.MODEL LO', '\n'.join(line for line in directives if line))


def check(exe, root):
    root.mkdir(exist_ok=False, parents=True)
    total = 0
    worst = 0.
    command = 'DC INITIAL ERR=1e-4'
    for ref in (0., 25., 298.15):
        for j, drive in enumerate((60., 1., .1, 1.e-4, 1.e-6, 1.e-12, 1.e-18)):
            if ref and drive < 1.e-5:
                continue
            for k, leak in enumerate((1.e-5, 1., 2.)):
                data = options(pair(drive=drive, leak=leak, command=command), ref)
                (a, b), log = run(exe, root, f'p{ref}_{j}_{k}', data)
                signal = drive / (2 + leak)
                diff = max(abs(a-ref-signal), abs(b-ref+signal)) / signal
                kcl = max(abs(a-b+leak*(a-ref)-drive), abs(b-a+leak*(b-ref)+drive))
                if not (diff <= 1.e-4 and kcl <= 5.e-8*drive+1.e-25 and 'confirmations=2' in log):
                    raise AssertionError((ref, drive, leak, a, b, diff, kcl))
                worst = max(worst, diff)
                total += 1
    # In the same field a distant 1 V potential permits a 100 uV change.
    # An additional local target must still track the weak differential signal.
    for j, drive in enumerate((1.e-14, 1.e-20)):
        mixed = pair(drive=drive, command=command).replace('SUBCIRCUIT N=2', 'SUBCIRCUIT N=3')
        mixed = mixed.replace('.END MODEL HI', 'G2 G N2 GND 1\nI2 I N2 GND DC=1 DC0=1\n.END MODEL HI')
        cycles = []
        errors = []
        for k, hint in enumerate(('', 'FIELD_PROBE FINE N0 N1 0', 'FIELD_NODE FINE N2 OTHER 0')):
            (a, b), log = run(exe, root, f'mixed{j}_{k}', options(mixed, probe=hint, balance=1.e-6, absolute=1.e-16))
            cycles.append(int(re.search(r'cycles=(\d+)', log)[1]))
            errors.append(abs((a-b)*1.000005/drive-1))
            total += 1
        if not (max(errors[1:]) <= 1.e-4 and min(cycles[1:]) >= cycles[0]):
            raise AssertionError((cycles,errors))
        print(f'drive={drive:.1e} cycles={cycles} relative errors={errors}')
    (a,b), log = run(exe,root,'nonlinear',options(iteration_law(command)))
    if not (math.isclose(a,1/3,rel_tol=1.e-6) and math.isclose(b,-1/3,rel_tol=1.e-6)):
        raise AssertionError((a,b,log[-250:]))
    total += 1
    for j, (hint, reason) in enumerate((
        ('FIELD_NODE COARSE N0 HEAT 0','must target the finest'),
        ('FIELD_PROBE COARSE N0 - 0','must target the finest'),
        ('FIELD_PROBE FINE N0 N0 0','invalid or repeated option'),
        ('FIELD_NODE FINE N0 HEAT 0\nFIELD_PROBE FINE N0 N1 0','one field'),
        ('FIELD_NODE FINE N0 ELECTRIC 0\nFIELD_NODE FINE N0 ELECTRIC 0','invalid or repeated option'))):
        run(exe, root, f'bad{j}', options(pair(),probe=hint), failure=reason)
        total += 1
    # Even when the differential component is almost exact, a high
    # conductance on the coarse grid can hide a common 1 V offset.
    for j, leak in enumerate((1.e-5,1.e-7,1.e-8,1.e-9,1.e-10,1.e-11,1.e-12)):
        for k, coarse in enumerate((leak,leak*1.e3,.02,1.)):
            data = options(pair(leak=leak,command=command,limit=125),probe='')
            data = re.sub(r'G0 G N0 GND [^\n]+','G0 G N0 GND '+str(coarse),data,count=1)
            data = data.replace('.END MODEL HI',f'IK I N0 GND DC={leak*2} DC0={leak*2}\n.END MODEL HI')
            (u,v), log = run(exe,root,f'offset{j}_{k}',data)
            half = (1+leak)/(2+leak)
            err = max(abs(u-1-half),abs(v-1+half))/(1+half)
            match = re.search(r'Multigrid passive: bound/limit=(\S+)',log)
            if not (match and float(match[1]) <= 1. and err <= 1.e-4):
                raise AssertionError((leak,coarse,u,v,err,log[-600:]))
            worst = max(worst,err)
            total += 1
    # The fine problem is floating even though the coarse grid has a return.
    floating = pair(command=command)
    floating = re.sub(r'G[01] G N[01] GND [^\n]+\n','',floating.split('.MODEL HI')[1])
    floating = pair(command=command).split('.MODEL HI')[0]+'.MODEL HI'+floating
    run(exe, root, 'floating', options(floating), failure='Unreferenced passive network')
    total += 1
    # Explicit optional mixing. The two-node odd mode is easy to combine.
    for j, src in enumerate((pair(command=command), iteration_law(command))):
        data = options(src).replace('.END OPTIONAL','MG_EXTRAPOLATION STATELESS\n.END OPTIONAL')
        (a, b), log = run(exe,root,f'mix{j}',data)
        exact = 1/(2.00001 if not j else 3.)
        if not (abs(a-exact)<1.e-6 and abs(b+exact)<1.e-6 and 'Multigrid mix:' in log):
            raise AssertionError((j,a,b,log[-600:]))
        total += 1
    for j, (hint, reason) in enumerate((
        ('MG_EXTRAPOLATION STATELESS','requires CONVERGENCE FIELD'),
        ('MG_EXTRAPOLATION STATELESS\nMG_EXTRAPOLATION STATELESS','invalid or repeated option'),
        ('MG_EXTRAPOLATION ALWAYS','invalid or repeated option'))):
        data = options(pair()).replace('CONVERGENCE FIELD 0.0 1e-08 1e-25\nFIELD_PROBE FINE N0 N1 0',hint)
        run(exe,root,f'badmix{j}',data,failure=reason)
        total += 1
    # One well-resolved 1 V signal and a differential branch close to 25 V.
    # A sub-ulp branch correction can satisfy KCL without making a requested
    # measurement representable in the double output.
    for j, drive in enumerate((1.e-10, 1.e-14, 1.e-18)):
        raw = pair(leak=1., drive=drive, command=command, limit=18)
        raw = raw.replace('SUBCIRCUIT N=2', 'SUBCIRCUIT N=3')
        raw = raw.replace('.END MODEL HI','G2 G N2 GND 1\nI2 I N2 GND DC=1 DC0=1\n.END MODEL HI')
        for k, hint in enumerate(('', 'FIELD_PROBE FINE N0 N1 0')):
            expected = 'Did not converge' if k and j else None
            result = run(exe,root,f'low{j}_{k}',options(raw,25.,probe=hint),failure=expected)
            if result:
                (a,b),log = result
                if 'Multigrid compensated balances:' not in log:
                    raise AssertionError(log[-600:])
                if max(abs(a-25.-drive/3.),abs(b-25.+drive/3.)) > math.ulp(25.):
                    raise AssertionError((j,k,a,b))
                if k and abs(1.5*(a-b)/drive-1.)>1.e-4:
                    raise AssertionError((j,k,a,b))
            total += 1
    # A very weak coarse return path makes successive corrections grow
    # without bound. A nested fine node enables the nonlinear sweep. The
    # balance checker must never terminate the process with an uncaught
    # exception, even with stateless extrapolation enabled.
    unstable = iteration_law(command).replace('G0 G N0 GND 1', 'G0 G N0 GND 1e-10', 1)
    unstable = unstable.replace('I1 I N1 GND DC=-1 DC0=-1', 'I1 I N1 GND DC=1 DC0=1')
    unstable = unstable.replace('.MODEL HI SUBCIRCUIT N=2',
        '.MODEL LEAF SUBCIRCUIT X=1 N=1\nGR G N0 X0 1\n.END MODEL LEAF\n'
        '.MODEL HI SUBCIRCUIT N=2\nLEAF0 MODEL LEAF N0')
    for j, hint in enumerate(('', 'MG_EXTRAPOLATION STATELESS\n')):
        data = options(unstable).replace('.END OPTIONAL', hint + '.END OPTIONAL')
        run(exe, root, f'diverged{j}', data, failure='invalid balance in cycle')
        total += 1
    # Weak coupling to two cold nodes. A coarse correction can reinsert
    # a defect of order eps*max(T) at a near-zero node on every cycle.
    cold = pair(leak=1.,command=command)
    cold = cold.replace('.MODEL HI SUBCIRCUIT N=2',
        '.MODEL HI SUBCIRCUIT N=3\nG12 G N1 N2 .25\nG2 G N2 GND 1')
    cold = cold.replace('GL G N0 N1 1\nG0 G N0 GND 1','GL G N0 N1 1e-15\nG0 G N0 GND 3.7')
    cold = cold.replace('I1 I N1 GND DC=-1 DC0=-1','')
    cold = cold.replace('SRC N0 0.5\nSRC N1 0.5','SRC N0 0.4\nSRC N1 0.3\nSRC N2 0.3')
    cold = cold.replace('.END LEVEL 1',
        '.GLOBALPROLONGATION N2\nSRC N0 1\n.END GLOBALPROLONGATION N2\n.END LEVEL 1')
    factor = 1.e-15/(1.2+1.e-15)
    exact = 1./(3.7+1.e-15*(1.-factor))
    for j, hint in enumerate(('', 'FIELD_PROBE FINE N1 - 0', 'FIELD_PROBE FINE N2 - 0')):
        measured = cold if j!=2 else cold.replace('NODES FINE N0 N1','NODES FINE N0 N2')
        expected = exact*factor*(.2 if j==2 else 1.)
        (a,b),log = run(exe,root,f'cold{j}',options(measured,probe=hint))
        if not (abs(a/exact-1.) < 1.e-11 and abs(b/expected-1.) < 1.e-7 and
                'confirmations=2' in log):
            raise AssertionError((a,b,log[-600:]))
        total += 1
    # A finite iteration request must not be reported as convergence.
    _, log = run(exe, root,'fixed',options(pair(command=command+' ITERS=3')))
    if 'cycles=3 ' not in log or 'fixed count, not converged' not in log:
        raise AssertionError(log[-250:])
    run(exe, root, 'budget', options(pair(limit=1)), failure='Did not converge')
    run(exe, root, 'storage', options(pair(command=command, drive=1.e-18, limit=24),25),
        failure='Did not converge')
    print(f'MG FIELD {total+3} checks PASS, maximum relative error {worst:.9g}')


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('--solver', type=Path, required=True)
    p.add_argument('--output', type=Path, required=True)
    args = p.parse_args()
    check(args.solver.resolve(), args.output)
