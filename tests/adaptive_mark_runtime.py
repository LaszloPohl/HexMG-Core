from pathlib import Path
import argparse
import re
import subprocess as sp


def example():
    return """HEXMG 1.0
.OPTIONAL HEXMG_OPT 1
CONVERGENCE FIELD 0 1e-8 1e-12
TRANSIENT_INITIAL_STATE C DEFAULT_RAILS
ADAPTIVE_VOLTAGE C .1 1e-7 160
ADAPTIVE_DELTA C N0 .15
ADAPTIVE_DELTA C B0 .07
.END OPTIONAL
.MODEL ROOT SUBCIRCUIT N=1 B=1
G G N0 R0 1
C C N0 R0 1
I I N0 R0 PWL(0 1 1 1 1.000000000001 0 2 0)
H HYS_1 N0 B0 .15 .55 .1
.END MODEL ROOT
.CREATE C ROOT GND=R0
.PROBE P V C N0 B0
.RUN C TIMESTEP DT=1 ERR=1e-9
.RUN C TIMESTEP DT=1 ERR=1e-9
.SAVE RAW FILE="result.txt" P
.END
"""


def watch(source,rule):
    return source.replace('.MODEL ROOT', '.OPTIONAL HEXMG_OBSERVE 1\n'+rule+'\n.END OPTIONAL\n.MODEL ROOT')


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--solver',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    exe=args.solver.resolve(strict=True)
    def run(name,text,bad=False):
        root=args.output/name
        root.mkdir(parents=True)
        (root/'input.hmg').write_bytes(text.encode('ascii'))
        result=sp.run([exe,'input.hmg'],cwd=root,capture_output=True,timeout=20)
        log=(result.stdout+result.stderr).decode('latin1')
        (root/'log.txt').write_text(log)
        output=root/'result.txt'
        if bad:
            assert result.returncode and not output.exists(),(name,log[-600:])
            return
        assert not result.returncode,(name,log[-600:])
        steps=re.findall(r'accepted t=(\S+) dt=(\S+)',log)
        return log,steps,output.read_bytes()

    base=example()
    clean,steps,result=run('reference',base)
    assert 'rejected' in clean
    rule='FIRST C N0 0 GE .35'
    log,actual,saved=run('measured',watch(base,rule+'\nFIRST C N0 71 GE .62\nFIRST C N0 1 LE -3\nFIRST C N0 2 LE .2\nFIRST C N0 3 GE .61'))
    assert actual==steps and saved==result
    predicted={}
    value=0.
    for t,dt in steps:
        x=float(dt)
        value=(value+(x if float(t)<=1. else 0.))/(1.+x)
        for key,hit in [(0,value>=.35),(71,value>=.62),(2,value<=.2),(3,value>=.61)]:
            if hit:predicted.setdefault(key,(float(t),value))
    assert value<.3 and predicted[0][0]<1.
    marks=re.findall(r'HEXMG_MARK C (\d+) (\S+) (\S+)',log)
    assert len(marks)==len(predicted) and len({key for key,_,_ in marks})==len(marks),marks
    for key,t,measured in marks:
        when,v=predicted[int(key)]
        assert float(t)==when and abs(v-float(measured))<1e-12,(key,when,t,measured,v)
    ends=re.findall(r'HEXMG_MARKS C (\d+) (\d+) (\d+) (\S+)',log)
    assert [float(row[3]) for row in ends]==[1.,2.] and sum(int(row[2]) for row in ends)==len(steps)
    assert all(int(sites)==5 and int(count)==len(predicted) for sites,count,n,t in ends)
    for i,err in enumerate([rule+'\n'+rule,'FIRST C N0 0 GE nan','FIRST C N0 0 LE 1e9999',
                            'FIRST C N0 -1 GE 1','FIRST C N0 5 GT 1','FIRST C N0 0',
                            'FIRST C B0 0 GE .01','FIRST C R0 0 GE 1','FIRST D N0 1 GE 3',
                            'FIRST C N0.STEPSTART 0 GE .1','FIRST C N2 3 GE .1']):
        run('invalid'+str(i),watch(base,err),True)
    # First trial would pass .46, first accepted step is much smaller.
    trace,_,_=run('rollback',watch(base,'FIRST C N0 0 GE .46'))
    time,observed=re.search(r'HEXMG_MARK C 0 (\S+) (\S+)',trace).groups()
    assert float(time)<1. and .46<=float(observed)<.50,(time,observed)
    print(len(steps),'accepted steps,',len(marks),'first hits, 11 invalid inputs. Same saved values and step sequence.')


if __name__=='__main__':
    main()
