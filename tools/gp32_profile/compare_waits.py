"""Check event-mode output against a faithful GP32 replay with media enabled."""
from pathlib import Path
import sys


def compare_media(ref, event, end, frames, *, require_card=False):
    if (ref / "eeprom").read_bytes() != (event / "eeprom").read_bytes():
        raise ValueError(f"{event.name} EEPROM differs")
    if require_card or (ref / "card.hash").exists() or (event / "card.hash").exists():
        card = (ref / "card.hash").read_bytes()
        if len(card) != 8 or card != (event / "card.hash").read_bytes():
            raise ValueError(f"{event.name} card.hash differs or is incomplete")
    samples = 0
    with (ref / "media.tsv").open() as a, (event / "media.tsv").open() as b:
        for frame in range(end - frames + 1, end + 1):
            row = a.readline().split()
            if len(row) != 6 or int(row[0]) != frame or row != b.readline().split():
                raise ValueError(f"{event.name} media mismatch or missing at frame {frame}")
            samples += int(row[2])
        if a.read() or b.read():
            raise ValueError("unexpected trailing frames")
    return samples


def main():
    from profile_gp32 import compare_vblanks
    ref, event = map(Path, sys.argv[1:3])
    end = int(sys.argv[3])
    frames = compare_vblanks(ref / "vblanks", event / "vblanks", end, event=True)
    for name in ("regs", "cpsr", "pixels", "sdram"):
        if (ref / name).read_bytes() != (event / name).read_bytes():
            raise ValueError(f"{name} differs")
    samples = compare_media(ref, event, end, frames)
    print(f"frames={frames} stereo_samples={samples}")


if __name__ == "__main__":
    main()
