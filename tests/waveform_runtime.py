"""Black-box HMG regression. Pass --solver exe --output fresh-directory."""
import argparse
import ctypes
import math
import os
from pathlib import Path
import subprocess

PORTS = {
    'V': 'N0 GND', 'I': 'N0 GND', 'I2': 'N0 GND',
    'VIN': 'N0 GND N1', 'VIB': 'N0 GND B0',
    'IV': 'N0 GND R1 GND', 'IC': 'N0 GND R1',
    'FCI': 'F=_WAVE N0 GND 0', 'FCID': 'F=_WAVE N0 GND GND GND 1 0',
    'FCIM': 'F=_WAVE N0 GND N1 0', 'FCIMD': 'F=_WAVE N0 GND N1 GND GND 1 0',
    'FCB': 'F=_WAVE B0',
}
VOLTAGE = ('V', 'VIB', 'VIN')
TIME = '.RUN MAIN TIMESTEP DT=0.0078125 STEPS=256 ERR=1e-10'
SAVE = '.SAVE RAW APPEND FILE="data.res" U'


def deck(kind='V', wave='SINE', ac=False):
    ports = PORTS[kind]
    secondary = ' N1' if 'N1' in ports else ' B0' if 'B0' in ports else ''
    nodes = 'N=2' if secondary == ' N1' else 'N=1 B=1' if secondary else 'N=1'
    amplitude = '0.7' if kind in VOLTAGE else '0.00035' if kind in ('I2','IV','IC') else '0.0007'
    shape = {'SINE': f'SINE(0 {amplitude} 0.5)',
             'PULSE': f'PULSE(0 {amplitude} 0.25 0.125 0.125 0.25 1)',
             'PWL': f'PWL(0 0 0.5 {amplitude} 1.5 -{amplitude} 2 0)'}[wave]
    option = ' G=1G' if kind in VOLTAGE else ' MUL=2' if kind == 'I2' else ''
    if ac:
        option += ' AC=0.1 PHI=1.5707963267948966'
        secondary = ''
        if kind == 'IV':
            nodes = 'N=2'
            ports = 'N0 GND N1 GND'
            option += '\nVC V N1 GND 0 0 2 0 1G'
    lines = ['HEXMG 1.0']
    if kind in ('IC', 'IV'):
        lines.append('.RAILS=1 R1=2')
    lines.extend(['.MODEL DEMO SUBCIRCUIT '+nodes, f'J1 {kind} {ports} {shape}{option}'])
    if kind == 'FCB':
        lines.append('J2 IC N0 GND B0 1')
    lines.extend(['R1 R N0 GND 1000', '.END MODEL DEMO', '.CREATE MAIN DEMO GND=R0',
                  '.PROBE U V MAIN N0'+secondary, '.RUN MAIN DC INITIAL ERR=1e-10',
                  '.SAVE RAW FILE="data.res" U', '.RUN MAIN AC F=1000' if ac else TIME, SAVE, '.END'])
    return '\n'.join(lines)+'\n'


def target(wave, t):
    if wave == 'SINE':
        return .7 * math.sin(math.pi*t)
    if wave == 'PULSE':
        u = (t-.25) % 1
        return 0 if t < .25 else .7 * max(0, min(8*u, 1, 8*(.5-u)))
    return .7 * (2*t if t < .5 else 2*(1-t) if t < 1.5 else 2*(t-2))


def check(exe, root):
    root.mkdir(parents=True, exist_ok=False)

    def run(name, text, reject=None):
        d = root/name
        d.mkdir()
        (d/'case.hmg').write_text(text, encoding='ascii')
        p = subprocess.run([str(exe), 'case.hmg'], cwd=d, capture_output=True, timeout=15)
        log = (p.stdout+p.stderr).decode('latin1')
        (d/'log.txt').write_text(log)
        if reject:
            assert p.returncode == 1 and reject in log, (name, p.returncode, log[-300:])
            return
        assert p.returncode == 0, (name, p.returncode, log[-300:])
        return [list(map(float, s.split())) for s in (d/'data.res').read_text().splitlines() if s.strip()]

    def compare(row, expect):
        assert len(row) == len(expect), (row, expect)
        for actual, ref in zip(row, expect):
            # The official solver writes 6 significant digits to RAW files.
            assert math.isclose(actual, ref, rel_tol=5.1e-6, abs_tol=1e-10), (row, expect)

    for kind in PORTS:
        for wave in ('SINE','PULSE','PWL'):
            rows = run(kind+'_'+wave, deck(kind, wave))
            assert len(rows) == 257
            for i, row in enumerate(rows):
                v = target(wave, i/128)
                expect = [i/128, 1/128, v] if i else [v]
                if kind in ('VIN','VIB','FCIM','FCIMD','FCB'):
                    expect.append(v * (.001 if kind == 'FCB' else -.001))
                compare(row, expect)
    for kind in (*VOLTAGE, 'I','I2','IV'):
        rows = run(kind+'_ac', deck(kind, ac=True))
        assert len(rows) == 2
        compare(rows[0], [0])
        compare(rows[1], [1000, 0, {'I':100,'I2':200,'IV':200}.get(kind, .1)])
    tests = {
        'burst': ('PULSE(0 0.7 0.25 0.125 0.125 0.25 1 1)', lambda t: target('PULSE',t) if t<1.25 else 0),
        'square': ('PULSE(1 2 0.25 0 0 0.5 1 0)', lambda t: 1+int(.25 <= t%1 < .75)),
        'table': ('PWL(0.5 -2 1.5 2)', lambda t: max(-2,min(2,4*(t-1)))),
        'damped': ('SINE(0.1 0.7 1 0.25 0.5 60 0.75)',
                   lambda t: .1+.7*math.exp(-.5*t)*math.sin(2*math.pi*t+math.pi/3))}
    for key, (spec, fn) in tests.items():
        rows = run(key, deck().replace('SINE(0 0.7 0.5)', spec))
        assert len(rows) == 257
        for i, row in enumerate(rows):
            t = i/128
            compare(row[-1:], [fn(max(0,min(.75,t-.25)) if key == 'damped' else t)])

    # Both orientations of the input and both orientations of the output.
    lines = ['HEXMG 1.0','.MODEL DEMO SUBCIRCUIT N=4']
    for i in range(4):
        plus, minus = f'N{i} GND', f'GND N{i}'
        lines.extend([f'J{i} I {plus} 0.001 0.001 0.001 0', f'R{i} R {plus} 1000',
                      f'A{i} IV {minus if i&2 else plus} {minus if i&1 else plus} 0.0002 0.0002 0.0002 0'])
    lines.extend(['.END MODEL DEMO','.CREATE MAIN DEMO GND=R0','.PROBE U V MAIN N0 N1 N2 N3',
                  '.RUN MAIN DC ERR=1e-10','.SAVE RAW FILE="data.res" U','.RUN MAIN AC F=1000',SAVE,'.END'])
    dc, ac = run('iv_signs', '\n'.join(lines)+'\n')
    compare(dc, [1.25, 5/6, 5/6, 1.25])
    compare(ac, [1000, 1.25,0, 5/6,0, 5/6,0, 1.25,0])
    rc = deck().replace('N=1','N=2').replace('R1 R N0 GND 1000','R1 R N0 N1 1000\nC1 C N1 GND 0.0001').replace('MAIN N0','MAIN N0 N1')
    repeated = rc.replace(TIME+'\n'+SAVE+'\n', (TIME.replace(' STEPS=256','')+'\n'+SAVE+'\n')*256)
    assert len(run('steps',rc)) == len(run('explicit',repeated)) == 257
    assert (root/'steps/data.res').read_bytes() == (root/'explicit/data.res').read_bytes()
    for i, stmt in enumerate(('DC STEPS=2','TIMESTEP T=2 STEPS=4','TIMESTEP STEPS=3',
                             'TIMESTEP DT=1 DT=2 STEPS=2','TIMESTEP DT=1 F=2 STEPS=3',
                             'TIMESTEP DT=1 STEPS=2 STEPS=3','TIMESTEP DT=1 STEPS=0',
                             'TIMESTEP DT=1 STEPS=2x','TIMESTEP DT=1 STEPS=2.5',
                             'TIMESTEP DT=1 STEPS=-1','TIMESTEP DT=1 STEPS=4294967297')):
        text = deck().replace(TIME, '.RUN MAIN '+stmt).replace(SAVE, '')
        run(f'invalid_steps_{i}', text, 'STEPS must' if i >= 5 else 'STEPS requires')
    for kind in VOLTAGE:
        for value in ('0','-1'):
            run(kind+'_bad_g_'+value, deck(kind).replace('G=1G','G='+value), 'G must be positive')
    run('fraction',deck('I','PULSE').replace('0.25 1)','0.25 1 1.5)'), 'PULSE Ncycles')
    run('duplicate',deck('V','PWL').replace('1.5 -','0.5 -'), 'PWL times')
    run('wave_op',deck().replace('.MODEL DEMO','.FUNCTION F P=1 V=1\n_WAVE RET P0\n.END FUNCTION F\n.MODEL DEMO'), 'WAVE')
    run('wave_controller',deck().replace('.MODEL DEMO',
        '.MODEL C CONTROLLER A=2 P=2\nFUNCTION _WAVE\nLOAD - P0 P1\nSTORE A0 A1 -\n.END MODEL C\n.MODEL DEMO'), 'unknown built in function')
    for i, (op, args, expected) in enumerate((
        ('_POW RET P0 P1', '-2 3', -8), ('_POW RET P0 P1', '-2 0.25', 0),
        ('_POWC RET P0 0.25', '-2', 0), ('_CPOW RET -2 P0', '0.25', 0),
        ('_LOG RET P0 P1', '2 8', 3), ('_CLOG RET 2 P0', '8', 3),
        ('_LN RET P0', '2', math.log(2)), ('_LOG RET P0', '2', math.log(2)),
        ('_LN RET P0', '0', -332*math.log(2)-1),
        ('_SIGN RET P0', '0', 0), ('_SIGN RET P0', '-0.25', -1), ('_SIGN RET P0', '0.25', 1))):
        n = len(args.split())
        ports = 'P1 P2' if n == 2 else 'P1'
        circuit = f'''HEXMG 1.0
.FUNCTION FN P={n} V=1
{op}
.END FUNCTION FN
.MODEL DEMO SUBCIRCUIT N=1
J1 FCI P={n} F=FN({ports}) N0 GND 0 {args}
R1 R N0 GND 1
.END MODEL DEMO
.CREATE MAIN DEMO GND=R0
.PROBE U V MAIN N0
.RUN MAIN DC ERR=1e-10
.SAVE RAW FILE="data.res" U
.END
'''
        row, = run(f'scalar_{i}', circuit)
        compare(row, [expected])
    print('PASS 12 sources x 3 waves x 257 samples, AC, timing, IV, RC, scalar functions and invalid inputs')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--solver', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if os.name == 'nt':
        ctypes.windll.kernel32.SetErrorMode(0x8003)
    check(args.solver.resolve(strict=True), args.output.resolve())
