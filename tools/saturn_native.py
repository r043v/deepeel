#!/usr/bin/env python3
"""Iterative Saturn scout for deepeel auto. Only publish completed profiles."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def records(path, header, width):
    with path.open() as stream:
        if stream.readline().strip() != header:
            raise ValueError(path)
        for line in stream:
            word = line.strip().lower()
            if len(word) != width or not re.fullmatch('[0-9a-f]+', word):
                raise ValueError(path)
            yield word


def publish(path, header, rows):
    tmp = path.with_suffix('.tmp')
    tmp.write_text(header + '\n' + ''.join(row + '\n' for row in rows))
    tmp.replace(path)


def merge(out, work):
    header = 'deepeel-saturn-sh2-v1'
    words = set(records(work / 'seen.code', header, 4))
    for path in [out / 'coverage.sh2', *(out / 'found').glob('*.sh2')]:
        if path.exists():
            words.update(records(path, header, 4))
    publish(out / 'found/native.sh2', header, sorted(words))
    header = 'saturn-blocks-v1'
    blocks = {}
    merged = out / 'native/hot.blocks'
    for path in (merged, work / 'seen.blocks'):
        if path.exists():
            for row in records(path, header, 48):
                # Longer replays include the prefix. Never double-count it.
                blocks[row[8:]] = max(blocks.get(row[8:], 0), int(row[:8], 16))
    publish(merged, header, (f'{hits:08x}{key}' for key, hits in sorted(blocks.items())))
    print(len(words), 'SH2 words,', len(blocks), 'blocks', flush=True)


def main():
    exe, image, dest, bios, *movies = sys.argv[1:]
    out = Path(dest).resolve()
    root = out / 'native'
    root.mkdir(exist_ok=True)
    compiler = os.environ['DEEPEEL_SAT_NATIVE']
    player = root / 'current/build/saturn_host'
    if not player.exists():
        player = os.getenv('DEEPEEL_SAT_SEED')
    command = [compiler, '--system', 'saturn', '--target', 'pc']
    env = os.environ.copy()
    for key in ('M0_CODE', 'SATURN_BLOCK_PROFILE', 'M0_COVERAGE'):
        env.pop(key, None)

    def run(*args, **opts):
        subprocess.run(args, check=True, env=env, **opts)

    def play(host, replay, timeline, **extra):
        size = timeline.stat().st_size
        if not size or size % 8:
            raise ValueError(timeline)
        result = subprocess.run([host, *replay, '--pads', timeline], check=True,
                                env=dict(env, **extra), stdout=subprocess.PIPE, text=True)
        print(result.stdout, flush=True)
        if f' frame={size // 8} ' not in result.stdout or 'stop=running' not in result.stdout:
            raise RuntimeError('incomplete native replay')

    for index, movie in enumerate(movies):
        pads = root / f'{index}.pads'
        ident = Path(movie).parent.name
        flags = ['--id', ident] if re.fullmatch('[0-9]+[MS]', ident) else []
        run(Path(exe).with_name('saturnpads'), *flags, movie, image, pads)
        train = root / 'train.pads'
        train.write_bytes(pads.read_bytes()[:1500 * 8])
        replay = [image, '--mute'] + (['--bios', bios] if bios else [])
        for timeline in ([train, pads] if pads.stat().st_size > train.stat().st_size else [pads]):
            work = Path(tempfile.mkdtemp(dir=root, prefix='round-'))
            if not player:
                run(*command, '-o', work / 'seed', image)
                run('cmake', '-S', work / 'seed', '-B', work / 'bootstrap', '-DCMAKE_BUILD_TYPE=Release')
                run('cmake', '--build', work / 'bootstrap', '-j2', '--target', 'saturn_host')
                player = work / 'bootstrap/saturn_host'
            print('Collecting', timeline, 'with', player, flush=True)
            play(player, replay, timeline, M0_CODE=str(work / 'seen.code'),
                 SATURN_BLOCK_PROFILE=str(work / 'seen.blocks'),
                 SATURN_STATE_DUMP=str(work / 'reference'))
            merge(out, work)
            run(*command, '--coverage', out / 'found/native.sh2', '--coverage',
                root / 'hot.blocks', '-o', work / 'source', image)
            build = work / 'build'
            candidate = build / 'saturn_host'
            for stage in ('generate', 'use'):
                run('cmake', '-S', work / 'source', '-B', build, '-DCMAKE_BUILD_TYPE=Release',
                    '-DM0BOY_LTO=ON', '-DM0BOY_PGO=' + stage, f'-DM0BOY_PGO_DIR={build / "pgo"}')
                run('cmake', '--build', build, '-j2', '--target', 'saturn_host')
                dump = work / stage
                play(candidate, replay, train, SATURN_STATE_DUMP=str(dump))
                if stage == 'generate' and not list((build / 'pgo').rglob('*sh2*.gcda')):
                    raise RuntimeError('missing SH2 PGO counters')
            if not dump.stat().st_size or dump.read_bytes() != (work / 'generate').read_bytes():
                raise RuntimeError('PGO replay mismatch')
            if timeline.stat().st_size == train.stat().st_size and dump.read_bytes() != (work / 'reference').read_bytes():
                raise RuntimeError('native seed replay mismatch')
            link = work / 'next'
            link.symlink_to(work.name)
            link.replace(root / 'current')
            player = candidate
            print('Published', player, flush=True)


if __name__ == '__main__':
    main()
