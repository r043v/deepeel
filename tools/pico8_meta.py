"""Link both META modes from retained F0 corpus inputs, without uploading."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
import json
from pathlib import Path
import re
import subprocess
import tempfile

from pico8_baseline import GEN, ROOT, WORK, digest


def link(job):
    folder, cart, mode = job
    folder.parent.mkdir(exist_ok=True)
    with folder.with_suffix(".log").open("w") as log:
        def run(*cmd):
            subprocess.run(cmd, check=True, stdout=log, stderr=subprocess.STDOUT, timeout=300)

        run(GEN, cart, "--target", "meta", "-o", folder,
            *(["--meta-precise"] if mode == "precise" else []))
        with (folder / "platformio.ini").open("a") as ini:
            ini.write("\n    -Wl,-Map,firmware.map\n")
        try:
            run("pio", "run", "-j", "3", "-d", folder)
        except subprocess.CalledProcessError:
            log.flush()
            if "region `RAM' overflowed by" not in folder.with_suffix(".log").read_text():
                raise
    print(folder.parent.name, mode, flush=True)


def report(out):
    size = Path.home() / ".platformio/packages/toolchain-gccarmnoneeabi/bin/arm-none-eabi-size"
    rows = []
    for mode in sorted(out.glob("*/*/platformio.ini")):
        folder = mode.parent
        firmware = folder / ".pio/build/meta/firmware.elf"
        memory = (folder / "firmware.map").read_text().split("Linker script and memory map")[1]
        if not firmware.exists():
            log = folder.with_suffix(".log").read_text()
            excess = int(re.search(r"region `RAM' overflowed by (\d+) bytes", log)[1])
            ram = [int(re.search(r"^\." + key + r"\s+0x\w+\s+(0x\w+)", memory, re.M)[1], 16)
                   for key in ("data", "bss", "noinit")]
            if sum(ram) != 32768 + excess:
                raise ValueError(f"unexpected RAM layout {folder}")
            rows.append([folder.parent.name, folder.name, *[""]*5, *ram, sum(ram), -excess, "", "overflow"])
            continue
        symbols = subprocess.check_output([size.with_name("arm-none-eabi-nm"), firmware], text=True)
        if re.search(r"\bp8_(paths|routes|sites|identities|bindings)\b", symbols):
            raise ValueError(f"instrumentation in {folder}")
        sections = subprocess.check_output([size, "-A", firmware], text=True)
        sizes = {k: int(v) for k, v in re.findall(r"^(\.\S+)\s+(\d+)", sections, re.M)}
        flash = firmware.with_suffix(".bin").stat().st_size
        ram = sum(sizes[k] for k in (".data", ".bss", ".noinit"))
        if flash != sizes[".text"] + sizes[".ARM.exidx"] + sizes[".data"]:
            raise ValueError(f"unexpected flash layout {folder}")
        ro = sum(int(n, 16) for n in re.findall(
            r"^ \.rodata\S*\s+0x[0-9a-f]+\s+(0x[0-9a-f]+)", memory, re.M))
        if not 0 < ro < sizes[".text"]:
            raise ValueError(f"unexpected map {folder}")
        rows.append([folder.parent.name, folder.name, flash, 245760-flash, sizes[".text"]-ro,
                     ro, sizes[".ARM.exidx"], sizes[".data"], sizes[".bss"], sizes[".noinit"],
                     ram, 32768-ram, digest(firmware.with_suffix(".bin")), "linked"])
    with (out / "sizes.csv").open("w") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow("cart mode flash free_flash text_other rodata exidx data bss noinit ram free_ram sha256 status".split())
        writer.writerows(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("real", type=Path)
    parser.add_argument("synthetic", type=Path)
    args = parser.parse_args()
    records = [json.loads(line) for line in (args.real / "results.jsonl").read_text().splitlines()]
    if not any("cart" in r for r in records):
        parser.error("no real cartridges")
    expected = json.loads((ROOT / "tests/pico8_f0.json").read_text())
    for name in sorted(k for k in expected if "/" not in k):
        row = json.loads((args.synthetic / name / "results.json").read_text())[0]
        if row["index"] != name or row["sha256"] != expected[name]:
            raise ValueError(f"unexpected synthetic input {name}")
        records.append(row)
    out = Path(tempfile.mkdtemp(prefix="meta.", dir=WORK))
    print(out, flush=True)
    jobs = []
    for row in records:
        if "cart" in row:
            cart = Path(row["cart"])
            if digest(cart) != row["sha256"]:
                raise ValueError(f"changed input {cart}")
            for mode in ("fast", "precise"):
                jobs.append((out / str(row["index"]) / mode, cart, mode))
    if not jobs or len(set(j[0] for j in jobs)) != len(jobs):
        raise ValueError("empty or duplicate inputs")
    with ThreadPoolExecutor(max_workers=4) as pool:
        tasks = [pool.submit(link, job) for job in jobs]
        for task in tasks:
            task.result()
    report(out)


if __name__ == "__main__":
    main()
