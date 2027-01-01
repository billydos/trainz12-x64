"""Reconcile reviewed scenarios and the JFP0 process ledger; never infer a pass from an exit code."""
from collections import Counter
import re

from jfp_inventory import DATA, MODULES, catalog, progress, require, rows
from jfp_run import VARIANTS


def records(name):
    for row in rows(DATA / (name + '.tsv')):
        require(None not in row and all(row.values()), f'Incomplete {name} row: {row}')
        yield row


def review():
    probes = catalog()
    ids = set()
    fixes = {}
    for row in records('differences'):
        key = row['difference_id']
        require(key not in ids and row['class'] in ('RECONSTRUCTION_BUG', 'FIXTURE_BUG', 'RETAIL_QUIRK',
                                                    'INTENTIONAL_DIFFERENCE', 'SUSPECTED'), key)
        ids.add(key)
        commit, run = row['fix_commit'], row['verification_run']
        require((commit == '-') == (run == '-'), f'Incomplete fix reference: {key}')
        if commit != '-':
            require(re.fullmatch('[0-9a-f]{10,40}', commit), f'Invalid fix commit: {key}')
            fixes[key] = run
    contracts = set()
    for row in records('correspondence'):
        name = row['module'] + '_7c'
        require(name in MODULES and int(row['original_rva'], 16) > 0, row)
        source = row['source_symbol'].split(':')[0]
        folder = progress.ROOT / 'src/jet' / progress.FOLDER[name] / name
        require((folder / source).is_file(), source)
        contracts.add(row['contract_id'])
    verdicts = Counter()
    seen = set()
    failures, verified = set(), set()
    for row in records('observations'):
        require(row['contract_id'] in contracts, row)
        require(row['probe'] == '-' or row['probe'] in probes, row)
        require(row['difference_id'] == '-' or row['difference_id'] in ids, row)
        require(row['dimension'] in ('independence', 'ABI', 'static', 'differential', 'game'), row)
        require(row['verdict'] in ('PASS', 'FAIL', 'PARTIAL', 'BLOCKED', 'UNTESTED', 'N/A'), row)
        key = tuple(row[k] for k in ('contract_id', 'scenario', 'configuration', 'dimension', 'probe', 'run_id'))
        require(key not in seen, key)
        seen.add(key)
        verdicts[row['verdict']] += 1
        difference = row['difference_id']
        if difference in fixes:
            if row['run_id'] == fixes[difference]:
                require(row['verdict'] != 'FAIL', f'Failed verification: {difference}')
                if row['verdict'] == 'PASS':
                    verified.add((difference, row['contract_id']))
            elif row['verdict'] == 'FAIL':
                failures.add((difference, row['contract_id']))
    require(fixes.keys() <= {d for d, _ in failures}, 'Missing negative control for a fix')
    require(failures <= verified, f'Unverified failing contracts: {failures - verified}')
    expected = {(name, 'pair' if row['fixture'] == 'paired' else 'base'): row['arguments']
                for name, row in probes.items()}
    expected.update({(name, mode): args for name, cases in VARIANTS.items() for mode, args in cases})
    outcomes = Counter()
    for row in records('baseline'):
        key = row['probe'], row['mode']
        require(key in expected, f'Unexpected or duplicate baseline case: {key}')
        require(row['arguments'] == expected.pop(key), f'Changed baseline arguments: {key}')
        require(row['outcome'] in ('equal', 'different', 'nonzero', 'timeout', 'exit-zero'), row)
        outcomes[row['outcome']] += 1
    require(not expected, f'Missing baseline cases: {sorted(expected)}')
    print(f'{len(contracts)} seed contracts, {len(ids)} differences; scoped observations: {dict(verdicts)}')
    print(f'{len(fixes)} fix references with negative and passing controls')
    print(f'{len(probes)} programs; initial process outcomes: {dict(outcomes)}')


if __name__ == '__main__':
    review()
