"""Independent FIELD precision, cancellation and configuration checks."""
from pathlib import Path
import argparse
import struct
import subprocess as sp


def example(value, lines):
    return ('\n'.join([
        'HEXMG 1.0','.OPTIONAL HEXMG_OPT 1','CONVERGENCE FIELD 25 1e-8 1e-25',
        *lines,'.END OPTIONAL','.RAILS=2 R1=25','.MODEL M SUBCIRCUIT N=2',
        'L G N0 GND 1','R G N1 GND 1','J I N0 GND DC=30 DC0=30',
        f'K I N1 GND DC={value} DC0={value}', '.END MODEL M','.CREATE C M GND=R1',
        '.PROBE P HXIM DEF DOUBLE V 00112233445546778899AABBCCDDEEFF F47AC10B58CC4372A5670E02B2C3D479 C',
        '.PROBE P HXIM NODES C N0 N1','.RUN C DC INITIAL ERR=1e-4',
        '.SAVE HXIM FILE="state.hxim" P','.END',''])).encode('ascii')


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--solver',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    a=parser.parse_args()
    exe=a.solver.resolve(strict=True)
    runs=[
        ('zero',0,['FIELD_PROBE C N1 - 0'],''),
        ('exact',.1,['FIELD_PROBE C N1 - 0'],''),
        ('cool',-.1,['FIELD_NODE C N1 COOL 25','FIELD_PROBE C N1 - 0'],''),
        ('coolPeak',-55,['FIELD_PROBE C N0 N1 0'],''),
        ('tiny',1e-18,[],''),
        ('signalBelowUlp',1e-18,['FIELD_PROBE C N1 - 0'],'FIELD_PROBE cannot resolve'),
        ('absolute',1e-18,['FIELD_PROBE C N1 - 1e-17'],''),
        ('coldField',1e-18,['FIELD_NODE C N1 COLD 25'],'FIELD cannot resolve'),
        ('different',1,['FIELD_NODE C N1 COOL 25','FIELD_PROBE C N0 N1 0'],'one field'),
        ('alias',1,['FIELD_PROBE C N0 N0 0'],'invalid or repeated'),
        ('negative',1,['FIELD_PROBE C N1 - -1'],'invalid or repeated'),
        ('aux',1,['FIELD_NODE C N1 AUX 0','FIELD_PROBE C N1 - 0'],'one field'),
        ('none',1,['FIELD_NODE C N1 AUX 0','FIELD_NODE C N0 AUX 0'],'No solved physical'),
        ('repeat',1,['FIELD_NODE C N1 T 25','FIELD_NODE C N1 OTHER 25'],'invalid or repeated'),
        ('duplicate',1,['FIELD_PROBE C N1 - 0','FIELD_PROBE C N1 - 0'],'invalid or repeated'),
        ('old',1,['CONVERGENCE_NODE C N1 25 1e-5 1e-8'],'invalid or repeated'),
        ('short',1,['MAX_ITERATIONS 2'],'lacks two full'),
    ]
    for name,value,extra,err in runs:
        dest=a.output/name
        dest.mkdir(exist_ok=False,parents=True)
        (dest/'test.hmg').write_bytes(example(value,extra))
        p=sp.run([exe,'test.hmg'],cwd=dest,stdout=sp.PIPE,stderr=sp.STDOUT,timeout=10)
        text=p.stdout.decode('latin1')
        (dest/'out.log').write_bytes(p.stdout)
        output=dest/'state.hxim'
        if err:
            if not p.returncode or output.exists() or err not in text or 'Field iter 10 ' in text:
                raise RuntimeError((name,text[-800:]))
        else:
            if p.returncode or 'confirmations=2' not in text:
                raise RuntimeError((name,text[-800:]))
            if struct.unpack('<dd',output.read_bytes()[80:])!=(55.,25.+value):
                raise ValueError(name)
    print(f'{len(runs)} FIELD run checks passed')


if __name__=='__main__':
    main()
