"""Analyse les lignes DEEPEEL_SAT_FRAME_AUDIT de la fenêtre Saturn."""
import argparse
import statistics
from pathlib import Path


def summarize(path, first, last):
    rows = []
    with path.open(errors="replace") as stream:
        for line in stream:
            if not line.startswith("frame_audit "):
                continue
            row = list(map(int, line.split()[1:]))
            if first <= row[0] <= last:
                if len(row) != 11 or row[0] != first + len(rows):
                    raise ValueError(f"{path} trame invalide ou manquante vers {first + len(rows)}")
                if row[1:8] != sorted(row[1:8]) or (rows and row[1] < rows[-1][7]):
                    raise ValueError(f"{path} horloge incohérente à {row[0]}")
                rows.append(row)
    if len(rows) != last - first + 1:
        raise ValueError(f"{path} série incomplète")
    # Sampling happens after simulation. The next present is the first
    # one that could show this input, regardless of the game's own delay.
    intervals = [(b[3] - a[3]) / 1e6 for a, b in zip(rows, rows[1:])]
    latency = [(b[5] - a[3]) / 1e6 for a, b in zip(rows, rows[1:])]
    pairs = [a + b for a, b in zip(intervals, intervals[1:])]

    def percentile(values, rank):
        return statistics.quantiles(values, n=100, method="inclusive")[rank - 1]

    def mean_ms(start, end):
        return statistics.mean(r[end] - r[start] for r in rows) / 1e6

    return dict(fps=1000 / statistics.mean(intervals),
                p95_ms=percentile(intervals, 95), p99_ms=percentile(intervals, 99),
                pair_p95_ms=percentile(pairs, 95), input_present_p95_ms=percentile(latency, 95),
                run_ms=mean_ms(1, 2), present_ms=mean_ms(4, 5), wait_ms=mean_ms(6, 7),
                empty=sum(r[8] == 0 for r in rows), swaps=sum(r[9] for r in rows))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    parser.add_argument("--first", type=int, default=2701)
    parser.add_argument("--last", type=int, default=3299)
    args = parser.parse_args()
    if args.last - args.first < 3:
        parser.error("Il faut au moins quatre trames")
    for log in args.logs:
        try:
            stats = summarize(log, args.first, args.last)
        except (ValueError, OSError) as exc:
            parser.error(str(exc))
        print(log.name, *(f"{k}={round(v, 2)}" for k, v in stats.items()))
