"""Summarize a fixed range of presented guest fields from a TERRA_SUBMIT_TRACE build."""
import argparse
import csv
import math
from pathlib import Path
import statistics


def show_slowest_interval(rows):
    pairs = list(zip(rows, rows[1:]))
    for a, b in pairs:
        elapsed = b['actual_wait_total_ns'] - a['actual_wait_total_ns']
        if (not a['return_ns'] <= b['draw_start_ns'] <= b['submit_ns']
                or not 0 <= elapsed <= b['draw_start_ns'] - a['return_ns']
                or b['requested_wait_total_ns'] < a['requested_wait_total_ns']):
            raise ValueError('Drawing or pacing clocks disagree within the selected interval.')
    a, b = max(pairs, key=lambda pair: pair[1]['submit_ns'] - pair[0]['submit_ns'])
    elapsed = b['actual_wait_total_ns'] - a['actual_wait_total_ns']
    requested = b['requested_wait_total_ns'] - a['requested_wait_total_ns']
    print(f"Slowest interval, fields {a['field']}–{b['field']}, "
          f"{(b['submit_ns'] - a['submit_ns']) / 1e6:.3f} ms")
    print(f"  Previous SDL present {(a['return_ns'] - a['submit_ns']) / 1e6:.3f} ms, "
          f"frame pacing wait {elapsed / 1e6:.3f} ms ({requested / 1e6:.3f} ms requested), "
          f"other time before draw {(b['draw_start_ns'] - a['return_ns'] - elapsed) / 1e6:.3f} ms, "
          f"draw before submission {(b['submit_ns'] - b['draw_start_ns']) / 1e6:.3f} ms.")


def summarize(trace, first, last):
    with trace.open(newline='', encoding='utf-8') as source:
        rows = [dict((k, int(v)) for k, v in r.items()) for r in csv.DictReader(source)
                if first <= int(r['field']) <= last]
    if len(rows) < 2 or rows[0]['field'] != first or rows[-1]['field'] != last:
        raise ValueError('Both endpoints must be presented fields in the trace.')
    intervals = []
    for a, b in zip(rows, rows[1:]):
        if (a['field'] >= b['field'] or not a['submit_ns'] <= a['return_ns'] <= b['submit_ns']
                or a['audio_empty'] > b['audio_empty'] or a['audio_dropped'] > b['audio_dropped']):
            raise ValueError('The selected range contains a discontinuity in the fields, clock or audio counters.')
        intervals.append((b['submit_ns'] - a['submit_ns']) / 1e6)
    if rows[-1]['return_ns'] < rows[-1]['submit_ns']:
        raise ValueError('The final presentation returned before submission.')
    missing = last - first + 1 - len(rows)
    gaps = sum(b['field'] != a['field'] + 1 for a, b in zip(rows, rows[1:]))
    print(f'Fields {first}–{last}: {len(rows)} submissions, {missing} unpresented fields in {gaps} gaps.')
    for name, values in [('App submit interval', intervals),
                         ('Time in SDL_RenderPresent', [(r['return_ns'] - r['submit_ns']) / 1e6 for r in rows])]:
        values.sort()
        p95 = values[math.ceil(len(values) * .95) - 1]
        p99 = values[math.ceil(len(values) * .99) - 1]
        print(f'{name}: mean {statistics.mean(values):.3f} ms, p95 {p95:.3f} ms, p99 {p99:.3f} ms.')
    print(f'Audio queue counts within the selected fields: '
          f'{rows[-1]["audio_empty"] - rows[0]["audio_empty"]} empty, '
          f'{rows[-1]["audio_dropped"] - rows[0]["audio_dropped"]} chunks dropped.')
    if 'draw_start_ns' in rows[0]:
        show_slowest_interval(rows)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('trace', type=Path)
    parser.add_argument('first_field', type=int)
    parser.add_argument('last_field', type=int)
    args = parser.parse_args()
    try:
        summarize(args.trace, args.first_field, args.last_field)
    except (OSError, KeyError, ValueError) as exc:
        parser.exit(1, f'{exc}\n')
