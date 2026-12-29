"""Verify the cold DC predictor against one- and two-cell heat balances using only the standard library."""
import argparse
import json
import math
from pathlib import Path
import re
import struct
import subprocess

FIXTURE = Path(__file__).parent / 'fixtures' / 'cold_electrothermal.hmg'


def reference(u, kind, h):
    # theta is T - 25 C. The two electrical half-cells are identical.
    def branch(theta):
        current = 0.0005*u/(1 + (0.01*theta if kind.startswith('FC') else 0))
        power = u*current
        surface = theta - power/(0.004*(2.5 + 0.02*theta))
        emitted = 2e-6 * 5.670374419e-8 * ((surface + 298.15)**4 - 298.15**4)/(1/.8 + 1/.6 - 1)
        return surface, current, 2e-6*h*surface + emitted - power
    lo, hi = 0., 2000.
    assert branch(lo)[2] <= 0 <= branch(hi)[2]
    for _ in range(100):
        mid = (lo + hi)/2
        if branch(mid)[2] > 0:
            hi = mid
        else:
            lo = mid
    surface, current, _ = branch(mid)
    return mid, u/2, surface, -current if 'M' in kind else u/2


def model(u, kind, h, sunred):
    text = FIXTURE.read_text(encoding='ascii').replace('R1=3.0', 'R1='+str(u))
    text = text.replace('G G N4 R0 2e-5', 'G G N4 R0 '+str(2e-6*h))
    if not sunred:
        text = text[:text.index('.SUNREDTREE')] + text[text.index('.MODEL COUPLED'):]
        text = text.replace(' SUNRED=T', '')
    for i, label in enumerate(('ETL', 'ETR')):
        old = next(line for line in text.splitlines() if line.startswith(label+' '))
        tag = 'X3' if 'M' in kind else 'X2'
        law = f'{kind} P=1 F=ETC0({tag} X0 X1 P2)' if kind.startswith('FC') else kind
        meter = f'N{i+2} ' if 'M' in kind else ''
        params = '0 0.0005' if kind.startswith('FC') else '0.001'
        text = text.replace(old, f'{label} {law} N1 R{i} {meter}N0 N0 1 {params}')
    if 'M' not in kind:
        text = text.replace('N=5', 'N=3').replace('N4', 'N2').replace('CELL.N3', 'CELL.N1')
    return text


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--solver', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--baseline', action='store_true', help='Manual-proof build without optional guard support')
    args = parser.parse_args()
    exe = args.solver.resolve(strict=True)
    args.output.mkdir(parents=True, exist_ok=False)
    results = []

    def check(name, data, expected, reject=False):
        root = args.output / name
        root.mkdir()
        (root/'input.hmg').write_bytes(data.encode('ascii'))
        run = subprocess.run([str(exe), 'input.hmg'], cwd=root, capture_output=True, timeout=20)
        (root/'run.log').write_bytes(run.stdout + run.stderr)
        path = root/'result.hxim'
        ok = (run.returncode != 0 and not path.exists() and b'FUNCTION_RANGE' in run.stderr) if reject else (run.returncode == 0)
        error = None
        if not reject and ok:
            error = 0.
            for file in ('result.hxim', 'continued.hxim'):
                raw = (root/file).read_bytes()
                actual = struct.unpack(f'<{len(expected)}d', raw[80:])
                ok &= all(math.isclose(a, b, rel_tol=2e-9, abs_tol=1e-11) for a, b in zip(actual, expected))
                therm = (0, 2, 3, 5) if len(expected) == 7 else (0, 2)
                error = max(error, *(abs(actual[i] - expected[i]) for i in therm))
        results.append(dict(case=name, passed=ok, kelvin_error=error, exit=run.returncode))

    for kind in ('GD', 'GMD', 'FCID', 'FCIMD'):
        for h in (0, 10):
            for u in (-3., 0., .3, 3.):
                for tree in (False, True):
                    text = model(u, kind, h, tree)
                    text += '.RUN circuit DC ERR=1e-9\n.SAVE HXIM FILE="continued.hxim" IMAGE\n'
                    check(f'{kind}_{h}_{u}_{int(tree)}', text, reference(u, kind, h))
    # Two equal cells in series. Each dissipates the same power as the
    # one-cell reference, at twice the current and half the voltage.
    pair = FIXTURE.with_name('cold_electrothermal_pair.hmg').read_text(encoding='ascii')
    for u in (-3., 3.):
        text = pair.replace('R1=3.0', 'R1='+str(u))
        text += '.RUN circuit DC ERR=1e-9\n.SAVE HXIM FILE="continued.hxim" IMAGE\n'
        t, _, surface, flow = reference(u, 'FCIMD', 10)
        expected = (t, u/4, surface, t, 3*u/4, surface, 2*flow)
        check(f'pair_{u}', text, expected)
        plain = re.sub(r'(?ms)^\.OPTIONAL .*?^\.END OPTIONAL\n', '', text)
        check(f'plain_pair_{u}', plain, expected)
    if not args.baseline:
        for i, limit in enumerate(('1 *', '-298.15 1')):
            text = model(3., 'FCIMD', 10, True).replace('THRAD P0 -298.15 *', 'THRAD P0 '+limit)
            check(f'guard{i}', text, None, reject=True)
    (args.output/'report.json').write_text(json.dumps(results, indent=2)+'\n', encoding='utf-8')
    failed = [r['case'] for r in results if not r['passed']]
    print(f'{len(results)-len(failed)}/{len(results)} cold DC checks passed. Failures {failed}')
    return bool(failed)


if __name__ == '__main__':
    raise SystemExit(main())
