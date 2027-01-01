"""Convergence and relative-voltage controller test on a nonlinear RC load."""
from pathlib import Path
import subprocess
import tempfile
import re
import sys

def deck(power, iterations, allowed, step=1.e-6, extra=''):
    return f"""HEXMG 1.0
.OPTIONAL HEXMG_OPT 1
TRANSIENT_INITIAL_STATE C DEFAULT_RAILS
MAX_ITERATIONS {iterations}
ADAPTIVE_VOLTAGE C 20000000 {step} {allowed}
ADAPTIVE_VOLTAGE_NODE C N0
{extra}.END OPTIONAL
.FUNCTION law P=2 V=2
_SUB V0 P0 P1
_MUL V1 V0 V0
_MUL RET V1 V0
_MULC RET RET -1
.END FUNCTION law
.MODEL ROOT SUBCIRCUIT N=1
F0 FCI F=law(X0,X1) N0 R0 1
I0 I N0 R0 DC0={power} DC={power}
C0 C N0 R0 1
.END MODEL ROOT
.CREATE C ROOT GND=R0
.PROBE P V C N0
.RUN C TIMESTEP DT=1 ERR=1e-8
.SAVE RAW FILE="result.txt" P
.END
"""


def run(exe, raw):
    with tempfile.TemporaryDirectory() as work:
        folder=Path(work)
        (folder/'case.hmg').write_text(raw,encoding='ascii')
        r=subprocess.run([exe,'case.hmg'],cwd=folder,capture_output=True,timeout=20)
        log=(r.stdout+r.stderr).decode('latin1')
        pairs=[(float(t),float(dt)) for t,dt in re.findall(r'accepted t=(\S+) dt=(\S+)',log)]
        values=(folder/'result.txt').read_text() if (folder/'result.txt').exists() else ''
        return r.returncode,pairs,values,log

def response(steps,current):
    """Solve (u-u_old)/dt + u + u**3 = I by bracketing the positive root."""
    t=0.
    u=0.
    for when,dt in steps:
        assert when>t and abs(dt-(when-t))<1.e-14
        low,high=0.,current
        for _ in range(90):
            x=.5*(low+high)
            if (x-u)/dt+x+x**3 < current:
                low=x
            else:
                high=x
        t=when
        u=.5*(low+high)
    return u


def check(exe):
    n=0
    for power in (2.,5.,8.):
        for iterations in (3,4,5,7):
            code,reference,values,log=run(exe,deck(power,iterations,0))
            assert code==0 and reference[-1][0]==1.,log[-300:]
            expected=response(reference,power)
            assert abs(float(values.split()[-1])-expected)<5.e-8
            n+=1
            if len(reference)<=2:
                continue
            for accept in ('','ADAPTIVE_NONCONVERGENCE C ACCEPT_LAST\n'):
                for maximum in (1,len(reference)-2,len(reference)-1,len(reference)):
                    code,used,result,log=run(exe,deck(power,iterations,maximum,extra=accept))
                    assert used==reference[:min(maximum,len(reference))] or used==reference
                    assert len(used)<=maximum+1
                    if maximum<len(reference)-1:
                        assert code!=0 and not result and len(used)==maximum and used[-1][0]<1.
                        assert f'Intermediate-step limit of {maximum} reached' in log
                    else:
                        assert code==0 and used==reference and result==values
                    n+=1
    # In a genuinely resistive jump the voltage limit can be exceeded
    # at the hard cap. No extra state is created, and the step converges.
    raw=deck(1,10,1).replace('20000000','0.001').replace('C0 C N0 R0 1','')
    code,used,result,log=run(exe,raw)
    assert code==0 and used==[(1.e-6,1.e-6),(1.,1.-1.e-6)] and 'converged=0' not in log
    print(n+1,'nonlinear RC and jump cases passed')


if __name__=='__main__':
    check(Path(sys.argv[1]).resolve(strict=True))
