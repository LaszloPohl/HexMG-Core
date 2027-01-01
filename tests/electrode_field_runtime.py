"""Six electrothermal cells. A face at the centre carries almost no current."""
import argparse
import math
from pathlib import Path
import struct
import subprocess


def deck(alpha, width, reverse, relative):
    left, right = ('R1', 'R0') if reverse else ('R0', 'R1')
    lines = ['HEXMG 1.0', '.RAILS=2 R0=0 R1=1',
             '.OPTIONAL HEXMG_OPT 1', f'CONVERGENCE FIELD 0 1e-10 {relative:g}',
             *[f'FIELD_NODE C N{i} ELECTRIC 0' for i in range(6, 19)],
             'MAX_ITERATIONS 24', '.END OPTIONAL',
             '.FUNCTION FLOW P=5 V=1', '_ADD V0 P2 P3', f'_MULC V0 V0 {alpha/2:.17g}',
             '_MUL V0 V0 P4', '_SUB RET P1 P0', '_MUL RET RET V0', '.END FUNCTION FLOW',
             '.SUNREDTREE T', 'RED 1 0 0 0 0 3', 'RED 1 1 0 1 0 2', 'RED 1 2 0 4 0 5',
             'RED 2 0 1 1 1 2', 'RED 3 0 1 0 2 0', '.END SUNREDTREE T']
    edges = []
    cells = []
    face = 12
    for i in range(6):
        pins = [i, 6+i]
        branches = []

        def pin(index):
            if isinstance(index, str):
                return index
            if index not in pins:
                pins.append(index)
            return 'X'+str(pins.index(index))

        def thermal(a, b, g):
            branches.append(f'G {pin(a)} {pin(b)} {g:.17g}')
            edges.append((a, b, g, None))

        def half(a, b, k, g):
            branches.append(f'FCID P=1 F=FLOW(X0 X1 X2 X3 P2) {pin(a)} {pin(b)} {pin(k)} {pin(k)} 1 {g:.17g} {g:.17g}')
            edges.append((a, b, g, k))

        if i < 3:
            thermal(i, 'R0', 8/45)
        for step, conductance in [(3, 4/45), (1, .018)]:
            if (step == 3 and i >= 3) or (step == 1 and i % 3 == 2):
                continue
            j = i + step
            thermal(i, j, conductance)
            pin(6+j)
            half(6+i, face, i, 120*conductance)
            half(face, 6+j, j, 120*conductance)
            face += 1
        if i % 3 != 1:
            half(6+i, left if i % 3 == 0 else right, i, 2.16*width)
        lines.append(f'.MODEL U{i} SUBCIRCUIT X={len(pins)}')
        lines.extend(f'E{j} {r}' for j, r in enumerate(branches))
        lines.append(f'.END MODEL U{i}')
        cells.append(f'B{i} MODEL U{i} '+' '.join(f'N{j}' for j in pins))
    assert face == 19
    lines.extend(['.MODEL M SUBCIRCUIT N=19 SUNRED=T', *cells,
                  '.END MODEL M', '.CREATE C M GND=R0',
                  '.PROBE P HXIM DEF DOUBLE V 00112233445546778899AABBCCDDEEFF F47AC10B58CC4372A5670E02B2C3D479 C',
                  *['.PROBE P HXIM NODES C '+' '.join(f'N{j}' for j in range(i, min(i+8, 19))) for i in range(0, 19, 8)],
                  '.RUN C DC INITIAL ERR=1e-7', '.SAVE HXIM FILE="out.hxim" P', '.END', ''])
    return '\n'.join(lines).encode('ascii'), edges


def check(dest, edges, alpha):
    q = struct.unpack_from('<19d', (dest/'out.hxim').read_bytes(), 80)
    value = dict(enumerate(q), R0=0., R1=1.)
    net = {i: [] for i in value}
    for a, b, g, hot in edges:
        delta = value[a]-value[b]
        flow = delta*g
        if hot is not None:
            flow *= 1+alpha*value[hot]
            net[hot].append(-delta*flow)
        net[a].append(flow)
        net[b].append(-flow)
    assert all(0 < x < 50. for x in q[:6]) and all(0 < x < 1. for x in q[6:])
    assert max(abs(math.fsum(net[i])) for i in range(19)) < 2.e-12
    assert abs(math.fsum(net['R1'])-math.fsum(q[:3])*8/45) < 2.e-12
    assert max(abs(q[i]-.5) for i in (7, 10, 14)) < 2.e-13
    return q


if __name__ == '__main__':
    args = argparse.ArgumentParser()
    args.add_argument('--solver', type=Path, required=True)
    args.add_argument('--output', type=Path, required=True)
    options = args.parse_args()
    fails = []
    count = 0
    for a in (0., -.035, .16):
        for width in (.16, .47, .8):
            for tol in (1.e-12, 1.e-25):
                pair = []
                for reverse in (False, True):
                    path = options.output/f'{a}_{width}_{tol}_{int(reverse)}'
                    path.mkdir(parents=True, exist_ok=False)
                    data, edges = deck(a, width, reverse, tol)
                    (path/'test.hmg').write_bytes(data)
                    p = subprocess.run([options.solver.resolve(), 'test.hmg'], cwd=path, stdout=subprocess.PIPE,
                                       stderr=subprocess.STDOUT, timeout=15)
                    (path/'out.log').write_bytes(p.stdout)
                    count += 1
                    if p.returncode:
                        fails.append(path.name)
                    else:
                        pair.append(check(path, edges, a))
                if len(pair) == 2:
                    u, v = pair
                    assert max(abs(u[i]-v[i]) for i in range(6)) < 1.e-10
                    assert max(abs(u[i]+v[i]-1.) for i in range(6, 19)) < 1.e-12
    print(count, 'runs, failures:', len(fails), fails[:10])
    if fails:
        raise SystemExit(1)
