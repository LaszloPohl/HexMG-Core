"""One-way and reciprocal GYR stamps with repeated terminals and rails."""
from argparse import ArgumentParser
from pathlib import Path
from field_multigrid_runtime import options
from multigrid_convergence_runtime import pair,run


def check(solver,out):
    out.mkdir(parents=True,exist_ok=False)
    count=0
    worst=0.
    # An attached shunt at each terminal and a unit connection between
    # terminals. Solve the independent 2 by 2 matrix for each pin mapping.
    for ref in (0.,25.):
        for target in ((0,1),(1,0),(0,2),(2,1),(1,1)):
            for sense in ((0,1),(1,0),(0,2),(2,1),(1,1)):
                for forward,reverse in ((.1,0.),(-.15,0.),(0.,0.),(.08,.14)):
                    a,b=target
                    c,d=sense
                    pins=' '.join(('N0','N1','GND')[i] for i in (a,b,c,d))
                    text=options(pair(leak=1.,command='DC INITIAL ERR=1e-5'),ref)
                    text=text.replace('.END MODEL HI',f'Q GYR {pins} {forward} {reverse}\n.END MODEL HI')
                    M=[[2.,-1.],[-1.,2.]]
                    for y in range(2):
                        for x in range(2):
                            M[y][x]+=forward*((a==y)-(b==y))*((c==x)-(d==x))
                            M[y][x]-=reverse*((c==y)-(d==y))*((a==x)-(b==x))
                    det=M[0][0]*M[1][1]-M[0][1]*M[1][0]
                    exact=ref+(M[1][1]+M[0][1])/det,ref-(M[0][0]+M[1][0])/det
                    result,log=run(solver,out,f'q{count}',text)
                    err=max(abs(p-q) for p,q in zip(exact,result))
                    if not err<1.e-7 or 'confirmations=2' not in log:
                        raise AssertionError((count,pins,ref,forward,reverse,result,exact,err))
                    worst=max(worst,err)
                    count+=1
    print(f'MG controlled readouts {count} PASS, maximum absolute error {worst:.9g}')


if __name__=='__main__':
    a=ArgumentParser()
    a.add_argument('--solver',required=True,type=Path)
    a.add_argument('--output',required=True,type=Path)
    p=a.parse_args()
    check(p.solver.resolve(),p.output)
