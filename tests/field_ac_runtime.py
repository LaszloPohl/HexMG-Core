"""Independent AC FIELD and HXIM rounding checks, fresh directory only."""
import argparse
import cmath
import math
from pathlib import Path
import re
import struct
import subprocess

PROBE = 'HXIM DEF {} V 00112233445546778899AABBCCDDEEFF F47AC10B58CC4372A5670E02B2C3D479 C'


def deck(elements, commands, n=2, protected=(), reference=0., extra=(), nodes='N0 N1'):
    return '\n'.join([
        'HEXMG 1.0','.OPTIONAL HEXMG_OPT 1',f'CONVERGENCE FIELD {reference} 1e-8 1e-25',
        *protected,'.END OPTIONAL',*extra,f'.MODEL M SUBCIRCUIT N={n}',*elements,
        '.END MODEL M','.CREATE C M GND=R0',
        '.PROBE P '+PROBE.format('DOUBLE'),'.PROBE P HXIM NODES C '+nodes,
        '.PROBE Q '+PROBE.format('FLOAT'),'.PROBE Q HXIM NODES C '+nodes,
        *commands,'.END',''])


def save(label, all_formats=False):
    return [f'.SAVE HXIM FILE="{label}.hxim" P']+(
        [f'.SAVE HXIM FILE="{label}.f32" Q'] if all_formats else [])


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--solver',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    a=parser.parse_args()
    exe=a.solver.resolve(strict=True)
    a.output.mkdir(exist_ok=False,parents=True)
    count=0

    def run(name,text,reason=''):
        nonlocal count
        d=a.output/name
        d.mkdir()
        (d/'input.hmg').write_text(text,encoding='ascii')
        p=subprocess.run([exe,'input.hmg'],cwd=d,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=20)
        (d/'out.log').write_bytes(p.stdout)
        log=p.stdout.decode('latin1')
        if reason:
            assert p.returncode and reason in log,(name,log[-560:])
        else:
            assert p.returncode==0,(name,log[-560:])
        count+=1
        return d,log

    def read(d,label,fmt):
        raw=(d/label).read_bytes()
        assert len(raw)==80+struct.calcsize('<'+fmt),(label,len(raw))
        return struct.unpack('<'+fmt,raw[80:])

    def check(v,expected,tol=2.e-13):
        nonlocal count
        assert abs(v-expected) <= tol*max(abs(expected),1.e-30),(v,expected)
        count+=1

    # Repeat frequencies after a large change, at fixed amplitude and phase
    # within each sweep. The DC reference is unrelated to AC.
    for phase in (0.,.61,-1.7):
        for strength in (1.e-18,1.,1.e7):
            lines=['.RUN C DC ITER']
            freqs=[7.,1.e4,1.e-2,7.,7.]
            for i,f in enumerate(freqs):
                lines += [f'.RUN C AC F={f} ERR=1e-9',*save('v'+str(i),True)]
            d,log=run(f'rc_{phase}_{strength}',deck([
                'R G N0 GND 0.3','R1 G N1 GND 3','Z C N0 N1 0.001',
                f'I I N0 GND 0 0 {strength} {phase}'],lines,reference=25,
                protected=['FIELD_NODE C N1 THERMAL 25','FIELD_PROBE C N1 - 0']))
            assert log.count('AC FIELD:')==len(freqs) and log.count('FIELD HXIM warning:')>=1,log[-560:]
            assert log.count('protected=1')==len(freqs)
            for i,f in enumerate(freqs):
                y=2j*math.pi*f*.001
                current=strength*cmath.exp(phase*1j)
                u=current*(3+y)/(.9+3.3*y)
                v=current*y/(.9+3.3*y)
                vals=read(d,f'v{i}.hxim','dddd')
                check(complex(*vals[:2]),u)
                check(complex(*vals[2:]),v)
                rounded=read(d,f'v{i}.f32','ffff')
                assert rounded==struct.unpack('<ffff',struct.pack('<ffff',*vals))
                error=max(abs(complex(*vals[j:j+2])-complex(*rounded[j:j+2])) for j in (0,2))
                check(float(re.search(rf'v{i}\.f32 rounding=(\S+)',log)[1]),error)

    # Protect a difference even when each endpoint is representable.
    for g,absolute,fails in ((1e5,0,False),(1e14,0,True),(1e14,1.e-16,False)):
        d,log=run(f'diff_{g}_{absolute}',deck([
            f'LINK G N0 N1 {g}','R G N1 GND 1','IS I N0 GND 0 0 .1 .3'],
            ['.RUN C DC ITER','.RUN C AC F=1000 ERR=1e-4',*save('diff',True)],
            protected=[f'FIELD_PROBE C N0 N1 {absolute}']),
            'AC FIELD_PROBE cannot resolve' if fails else '')
        if fails:
            assert not (d/'diff.hxim').exists()
        else:
            vals=read(d,'diff.hxim','dddd')
            check(complex(*vals[2:]),.1*cmath.exp(.3j))
            expected=.1*cmath.exp(.3j)/g
            assert abs(complex(*vals[:2])-complex(*vals[2:])-expected)<=max(absolute,1.e-4*abs(expected))
            assert 'FIELD HXIM warning:' in log

    # Check the absolute Celsius output with the correct per-node reference
    # in both DC and a time step. The saved float misses 0.01 microkelvin.
    for limit in (0.,1.e-6):
        d,log=run(f'thermal_{limit}',deck([
            'L G N0 R1 1','R G N1 R1 1','J I N0 R1 DC=30 DC0=30','I I N1 R1 DC=.0001 DC0=.0001'],
            ['.RUN C DC INITIAL ERR=1e-4',*save('first',True),'.RUN C TIMESTEP DT=.001 ERR=1e-4',*save('second',True)],
            protected=['FIELD_NODE C N0 TH 25','FIELD_NODE C N1 TH 25',f'FIELD_PROBE C N1 - {limit}'],
            extra=['.RAILS=2 R1=25']))
        assert log.count('FIELD HXIM warning:')==(2 if not limit else 0),log[-700:]
        for label in ('first','second'):
            assert read(d,label+'.hxim','dd')==(55.,25.0001)
            y=read(d,label+'.f32','ff')[1]
            check(abs(25.0001-y),float(re.search(rf'{label}\.f32 rounding=(\S+)',log)[1]))
            assert 8.e-7<abs(25.0001-y)<9.e-7
    print(count,'AC FIELD and HXIM checks PASS')


if __name__=='__main__':
    main()
