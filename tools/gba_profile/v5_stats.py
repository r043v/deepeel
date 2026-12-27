"""Summarize three runs. Discard 60 frames from each timing series."""
from pathlib import Path
from statistics import median, mean
from math import ceil

for i in range(4):
    for mode in ('sdl','off','vk'):
        rows, rates = [], []
        for n in range(1,4):
            name = f'{i}.{n}.{mode}'
            series = [list(map(int,l.split())) for l in Path(name).read_text().splitlines() if l[0].isdigit()]
            assert len(series)==(300 if i==0 else 900)
            rows.extend(series[60:])
            count = next(int(l.split(',')[0]) for l in Path(name+'.stat').read_text().splitlines() if ',instructions:u,' in l)
            rates.append(count / series[-1][1])
        wall = sorted(r[-1] for r in rows)
        print(i,mode,round(mean(rates),2),*[round(mean(r[j] for r in rows)/(1 if j==6 else 1000),1) for j in range(2,8)],
              median(wall)/1000,wall[ceil(.95*len(rows))-1]/1000)
