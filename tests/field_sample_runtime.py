"""Interpolated point and line tolerances, fixed terminals and FLOAT output."""
import argparse
import math
from pathlib import Path
import re
import subprocess as sp
from field_runtime import example


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--solver', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    exe = args.solver.resolve(strict=True)
    runs = 0

    def check(name, lines, count=0, scale=None, error='', value=.1, single=False,
              partial=False, warning=None):
        nonlocal runs
        dest = args.output / name
        dest.mkdir(exist_ok=False, parents=True)
        data = example(value, lines)
        if single:
            data = data.replace(b'DEF DOUBLE', b'DEF FLOAT')
        if partial:
            data = data.replace(b'NODES C N0 N1', b'NODES C N0')
        (dest / 'test.hmg').write_bytes(data)
        proc = sp.run([exe, 'test.hmg'], cwd=dest, stdout=sp.PIPE, stderr=sp.STDOUT, timeout=12)
        (dest / 'out.log').write_bytes(proc.stdout)
        log = proc.stdout.decode('latin1')
        saved = (dest / 'state.hxim').exists()
        runs += 1
        if error:
            assert proc.returncode and error in log and not saved, (name, log[-500:])
            return
        assert not proc.returncode and 'confirmations=2' in log and saved, (name, log[-600:])
        results = re.findall(r'FIELD measurement C profile L samples=(\d+) scale=([^ ]+) limit=([^ ]+)', log)
        assert results, (name, log[-500:])
        n, peak, limit = results[-1]
        assert int(n) == count and math.isclose(float(peak), scale, abs_tol=1.e-14), results
        assert math.isclose(float(limit), scale*1.e-4, abs_tol=1.e-18), results
        if warning is not None:
            assert ('FIELD HXIM warning:' in log) == warning, (name, log[-500:])
        if partial:
            assert 'terms=1/2' in log and 'protected=0' in log, log[-500:]

    # The rail is 25, so the two solved signals above reference are 30
    # and 0.1. A fixed (absolute zero) terminal contributes -25.
    prefix = 'FIELD_SAMPLE C L '
    first = prefix + '11 N0 .25 .5'
    last = prefix + '11 N1 .25 0'
    more = prefix + '7 N0 .5 .5'
    check('point', [first, last], 1, 4.975)
    check('profile', [first, more, last], 2, 4.975)
    check('unsorted', [more, last, first], 2, 4.975)
    check('fixed', [prefix+'1 N0 0 1'], 1, 25.)
    check('reused', [first, last, prefix+'12 N1 1 0'], 2, 15., value=-15.)
    check('whole', [prefix+'1 N0 1 0', prefix+'2 N1 1 0'], 2, 30., value=1.e-18)
    check('tiny', [prefix+'1 N1 1 0'], error='cannot resolve', value=1.e-18)
    check('partial', [first, last], 1, 4.975, single=True, partial=True)
    check('cancel', [prefix+'1 N0 .25 0', prefix+'1 N1 .75 0'], 1, 7.5e-8,
          value=-9.9999999, single=True, warning=True)
    check('resolved', [first, last], 1, 4.975, single=True, warning=False)
    check('missing', [first], error='weights must sum')
    check('over', [first, prefix+'11 N1 .35 0'], error='weights must sum')
    check('incompatible', [more, 'FIELD_NODE C N1 OTHER 25', prefix+'2 N1 1 0'],
          error='one field')
    for name, line in [('duplicate', first), ('mixed', 'FIELD_PROFILE C L N1 - 0'),
                       ('negative', prefix+'2 N0 -.1 .5'), ('empty', prefix+'2 N1 0 0'),
                       ('fixed_negative', prefix+'2 N0 .3 -.1'), ('overflow', prefix+'2 N0 .3 .9'),
                       ('zero', prefix+'0 N1 1 0'), ('fraction', prefix+'1.5 N1 1 0'),
                       ('huge', prefix+'987654321021 N1 1 0'), ('nan', prefix+'3 N1 nan 0')]:
        check(name, [first, last, line], error='invalid or repeated')
    print(f'{runs} FIELD_SAMPLE checks PASS')


if __name__ == '__main__':
    main()
