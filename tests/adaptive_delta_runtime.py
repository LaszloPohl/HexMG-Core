"""Verify every committed RC step and an independent HYS_1 history."""
import argparse,re,subprocess
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--solver',required=True,type=Path)
p.add_argument('--output',required=True,type=Path)
a=p.parse_args()
exe=a.solver.resolve(strict=True)
base='''HEXMG 1.0
.OPTIONAL HEXMG_OPT 1
CONVERGENCE FIELD 0 1e-8 1e-12
TRANSIENT_INITIAL_STATE C DEFAULT_RAILS
ADAPTIVE_VOLTAGE C 0.1 1e-7 160
ADAPTIVE_DELTA C N0 .15
ADAPTIVE_DELTA C B0 .07
.END OPTIONAL
.MODEL ROOT SUBCIRCUIT N=1 B=1
G G N0 R0 1
C C N0 R0 1
I I N0 R0 DC0=1 DC=1
H HYS_1 N0 B0 .15 .55 .1
.END MODEL ROOT
.CREATE C ROOT GND=R0
.PROBE P V C N0 B0
.RUN C TIMESTEP DT=1 ERR=1e-9
.SAVE RAW FILE="result.txt" P
.END
'''

def run(key,text,ok=True):
    path=a.output/key
    path.mkdir(parents=True)
    (path/'input.hmg').write_bytes(text.encode('ascii'))
    r=subprocess.run([exe,'input.hmg'],cwd=path,capture_output=True,timeout=20)
    log=(r.stdout+r.stderr).decode('ascii','replace')
    (path/'log.txt').write_text(log)
    if (r.returncode==0)!=ok or (path/'result.txt').exists()!=ok:
        raise ValueError((key,r.returncode,log[-600:]))
    if not ok:
        specific={'unknown':'unknown instance name','stepstart':'STEPSTART is not accepted',
                  'minimum':'minimum step','steps':'intermediate-step limit'}
        if key in specific:assert specific[key] in log, log
        else:assert 'ADAPTIVE' in log or 'invalid or repeated' in log, log
        return
    pairs=re.findall(r'accepted t=(\S+) dt=(\S+)',log)
    ratios=re.findall(r'ADAPTIVE_DELTA: ratio=(\S+)',log)
    assert len(pairs)==len(ratios)>2 and 'ADAPTIVE_DELTA: rejected' in log
    t=x=h=0.
    for (end,dt),ratio in zip(pairs,ratios):
        dt=float(dt)
        power=0. if float(end)>1. else 1.
        y=(x+power*dt)/(1+dt)
        phase=max(0.,min(1.,max((y-.2)/.4,min(h,(y-.1)/.4))))
        expected=max(abs(y-x)/.15,abs(phase-h)/.07)
        assert abs(float(end)-t-dt)<1e-14 and expected<=1.00000000001
        assert abs(float(ratio)-expected)<1e-11
        x,h,t=y,phase,float(end)
    assert abs(t-(2. if 'PWL' in text else 1.))<1e-14
    times,dt,v,saved=map(float,(path/'result.txt').read_text().split())
    assert abs(v-x)<1.e-13 and abs(saved-h)<1.e-13 and abs(times-t)<1.e-13
    print(key,len(pairs),x,h)
    if key=='jump':
        assert log.count('rejected change=')==3
        assert log.count('change limit exceeded at minimum step')==2

run('history',base)
jump=base.replace("N=1 B=1","N=2 B=1").replace("G G N0",
    "U G N1 R0 1\nJ I N1 R0 PWL(0 1 1 1 1.000000000001 1.2 2 1.2)\nG G N0")
jump=jump.replace(".END OPTIONAL","ADAPTIVE_VOLTAGE_NODE C N1\n.END OPTIONAL")
jump=jump.replace('DC0=1 DC=1','PWL(0 1 1 1 1.000000000001 0 2 0)').replace(
    '.SAVE RAW','.RUN C TIMESTEP DT=1 ERR=1e-9\n.SAVE RAW')
run('jump',jump)

run('cool',base.replace('DC0=1 DC=1','PWL(0 1 1 1 1.000000000001 0 2 0)').replace(
    '.SAVE RAW','.RUN C TIMESTEP DT=1 ERR=1e-9\n.SAVE RAW'))
for key,bad in [('duplicate','B0 .07\nADAPTIVE_DELTA C B0 .12'),('nan','B0 nan'),
                ('zero','B0 0'),('negative','B0 -.2'),('overflow','B0 1e500'),
                ('range','N2 .07'),('rail','R0 .2'),('unknown','sub.A0 .1'),
                ('stepstart','N0.STEPSTART .1'),('missing','B0'),('tooMany','B0 .1 .1')]:
    run(key,base.replace('B0 .07',bad),False)
run('minimum',base.replace('1e-7 160','1 160'),False)
run('steps',base.replace('1e-7 160','1e-7 1'),False)
run('old',base.replace('CONVERGENCE FIELD 0 1e-8 1e-12','CONVERGENCE RELATIVE 0 1e-8 1e-12'),False)
run('acceptLast',base.replace('.END OPTIONAL','ADAPTIVE_NONCONVERGENCE C ACCEPT_LAST\n.END OPTIONAL'),False)
run('unbound',base.replace('ADAPTIVE_VOLTAGE C 0.1 1e-7 160',''),False)
run('badCircuit',base.replace('DELTA C B0','DELTA D B0'),False)
print('PASS 20 adaptive state checks')
