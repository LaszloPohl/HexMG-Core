"""Independent DC, AC, saved precision, grouped target and multigrid checks."""
from pathlib import Path
import argparse
import cmath
import math
import re
import struct
import subprocess as sp
from field_ac_runtime import deck, save
from field_multigrid_runtime import options
from multigrid_convergence_runtime import pair


def values(path):
    data = path.read_bytes()[80:]
    return struct.unpack('<' + 'd'*(len(data)//8), data)


def thermal(v, lines, nodes='N0 N1', both=False):
    commands = ['.RUN C DC INITIAL ERR=1e-4',*save('a',True)]
    if both:
        commands += ['.RUN C TIMESTEP DT=.001 ERR=1e-4',*save('b',True)]
    return deck(['R0 G N0 R1 1','R1 G N1 R1 1','A I N0 R1 DC=30 DC0=30',
                 f'B I N1 R1 DC={v} DC0={v}'],commands,protected=lines,
                extra=['.RAILS=2 R1=25'],reference=25,nodes=nodes)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--solver', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    exe = args.solver.resolve(strict=True)
    root = args.output
    root.mkdir(exist_ok=False, parents=True)
    total = 0

    def execute(text, failure=None):
        nonlocal total
        total += 1
        path = root/str(total)
        path.mkdir()
        (path/'case.hmg').write_bytes(text.encode('ascii'))
        p = sp.run([exe, 'case.hmg'], cwd=path, stdout=sp.PIPE, stderr=sp.STDOUT, timeout=15)
        log = p.stdout.decode('latin1')
        (path/'solver.log').write_bytes(p.stdout)
        if failure is not None:
            assert p.returncode and failure in log and not list(path.glob('*.hxim')), (total,log[-850:])
        else:
            assert p.returncode == 0, (total,log[-850:])
        return path, log

    # The first full step of this linear problem already solves the circuit.
    # Comparing roundoff currents with the zero initial branch magnitudes
    # used to provoke 101 damped updates without ever reaching equilibrium.
    linear = deck(['IN I N0 GND DC=0.1 DC0=0.1','GO G N0 GND 0.1',
                   *(f'A{i} G N{i-1} N{i} 10000.0' for i in range(1,7)),
                   'GB G N1 GND 0.123456789'],
                  ['.RUN C DC INITIAL ERR=1e-4',*save('linear')],n=7,
                  protected=['REDUCTION_PRECISION LEVEL0 DOUBLE'],
                  reference=25,extra=['.RAILS=2 R1=25'],nodes='N0 N1 N2 N3 N4 N5 N6')
    linear = linear.replace('GND=R0','GND=R1').replace('1e-25','1e-21')
    path, log = execute(linear)
    x = .1/(.1 + 1./(.0001 + 1./.123456789))
    y = x*10000./(10000.+.123456789)
    result = values(path/'linear.hxim')
    assert len(result)==7 and abs(result[0]-25.-x)<1e-10
    assert all(abs(v-25.-y)<1e-10 for v in result[1:])
    assert 'NEWTON_BACKTRACK' not in log and 'confirmations=2' in log, log[-850:]

    profile = ['FIELD_PROFILE C LINE N1 - 0','FIELD_PROFILE C LINE N0 - 0']
    # Unrepresentable tiny rise is allowed on one curve; making the same
    # sample its own measurement must still reject it.
    for small in (1e-18,-1e-18):
        path, log = execute(thermal(small,profile))
        assert values(path/'a.hxim')==(55.,25.) and 'protected=1' in log
        execute(thermal(small,profile+['FIELD_PROBE C N1 - 0']),'cannot resolve')
        execute(thermal(small,profile+['FIELD_PROFILE C SECOND N1 - 0']),'cannot resolve')
    # The rises 30 and -10 cancel with weights 1:3.
    for weight, other in [('1','3'),('1e307','3e307'),('1e-300','3e-300')]:
        group = [f'FIELD_AVERAGE C FACE N0 - {weight} 0',f'FIELD_AVERAGE C FACE N1 - {other} 0']
        path, log = execute(thermal(-10,group))
        assert values(path/'a.hxim')==(55.,15.)
    # A cold value very near 25 degrees loses the last bit on addition.
    # Choose the larger rise to be exactly 30 and a power-of-two weight.
    v = math.nextafter(-30./1024.,0.)
    paired = ['FIELD_AVERAGE C FACE N0 - 1 0','FIELD_AVERAGE C FACE N1 - 1024 0']
    execute(thermal(v,paired),'cannot resolve')
    execute(thermal(v,[s[:-1]+'1e-14' for s in paired]))
    # A float has enough resolution for the whole line but not its small
    # corner or a mean dominated by the corner. Verify the exact warning
    # amplitude for both DC and a time step, also with interleaved rows.
    w = 1e9
    mixed = [profile[0],'FIELD_AVERAGE C PLATE N0 - 1 0',profile[1],
             'FIELD_AVERAGE C PLATE N1 - 1e9 0','FIELD_PROBE C N1 - 0']
    path, log = execute(thermal(.0001,mixed,both=True))
    assert log.count('protected=3')==2 and log.count('FIELD HXIM warning:')==4,log[-1100:]
    for label in ('a','b'):
        x,y = values(path/(label+'.hxim'))
        f,g = struct.unpack('<ff',(path/(label+'.f32')).read_bytes()[80:])
        loss = abs(math.fsum([f-x,w*(g-y)]))/(1+w)
        actual = re.search(label+r'\.f32 series PLATE loss=(\S+) limit=(\S+)\. Use',log)
        assert actual and math.isclose(float(actual[1]),loss,rel_tol=1e-12)
        assert math.isclose(float(actual[2]),1e-4*abs((x-25+w*(y-25))/(w+1)),rel_tol=1e-12)
    _, log = execute(thermal(.0001,mixed,nodes='N0'))
    assert log.count('FIELD HXIM partial:')==2 and 'protected=0' in log, log[-800:]

    # The nodes have different phases. The complex average has a much
    # smaller amplitude than the weighted average of absolute values.
    for phi in (math.pi-.0003,-math.pi+.001,1.3):
        path, log = execute(deck(['A G N0 GND 1','B G N1 GND 1',
            'S I N0 GND 0 0 .45 .35',f'T I N1 GND 0 0 .15 {phi+.35:.17g}'],
            ['.RUN C DC ITER','.RUN C AC F=17 ERR=1e-10',*save('ac',True)],protected=[
                'FIELD_AVERAGE C PAIR N0 - 1 0','FIELD_AVERAGE C PAIR N1 - 3 0']))
        data = values(path/'ac.hxim')
        a,b = complex(*data[:2]),complex(*data[2:])
        amp = abs(a+3*b)/4.
        assert math.isclose(amp,abs(.45*cmath.exp(.35j)+.45*cmath.exp((.35+phi)*1j))/4.,rel_tol=1e-10)
        actual = re.search(r'ac\.f32 series PAIR loss=(\S+) limit=(\S+)\. Use',log)
        assert actual and math.isclose(float(actual[2]),amp*1.e-10,rel_tol=2e-11), log[-980:]

    # Exercise the passive residual bound and differences on a real V cycle.
    for leak in (1e-3,1e-5,1e-7):
        test = pair(leak=leak,command='DC INITIAL ERR=1e-4')
        protect = '\n'.join(['FIELD_PROFILE FINE PROFILE N0 - 0','FIELD_PROFILE FINE PROFILE N1 - 0',
                             'FIELD_AVERAGE FINE FACE N0 N1 3 0','FIELD_AVERAGE FINE FACE N1 N0 1 0'])
        path,_ = execute(options(test,probe=protect))
        a,b = values(path/'pair.hxim')
        assert abs(.5*(a-b)*(2.+leak)-1.) <= 1.e-4
        assert max(abs(a*(2.+leak)-1.),abs(b*(2.+leak)+1.)) <= 1.e-4

    for invalid in [
        ['FIELD_PROFILE C LINE N1 - 0'],
        ['FIELD_PROFILE C LINE N0 N1 -1'],
        ['FIELD_PROFILE C LINE N0 N1 1e-4'],
        ['FIELD_AVERAGE C LINE N0 N1 2 0'],
        ['FIELD_AVERAGE C NAME N0 N1 -1 0'],
        ['FIELD_AVERAGE C NAME N0 N1 0 0'],
        ['FIELD_AVERAGE C NAME N0 N1 nan 0'],
        ['FIELD_AVERAGE C NAME N0 N0 2 0'],
        ['FIELD_PROFILE C - N0 N1 0']]:
        execute(thermal(.1,profile+invalid),'invalid or repeated')
    execute(thermal(.1,profile+['FIELD_NODE C N0 ELEC 0']),'one field')
    execute(thermal(.1,['FIELD_AVERAGE C FACE N0 - 1e300 0',
                        'FIELD_AVERAGE C FACE N1 - 1e-300 0']),'weights')
    print(f'{total} protected profile and area checks passed')


if __name__ == '__main__':
    main()
