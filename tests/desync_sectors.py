"""Only newly visible, complete nonzero MODE1 payloads should be reported."""
import pathlib
import struct
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    track = pathlib.Path(tmp) / "track.bin"
    capture = pathlib.Path(tmp) / "test.dsy"
    payload = bytes(range(256)) * 8
    track.write_bytes(b"".join(bytes(15) + b"\x01" + data + bytes(288)
                               for data in (bytes(2048), payload)))
    with capture.open("wb") as stream:
        stream.write(b"DSY1")
        for frame, data in enumerate((payload, payload, payload[:-1] + b"X", payload)):
            ram = bytes(2048) + b"X" + data
            stream.write(struct.pack("<IHB4sI", frame, 1, 4, b"wram", len(ram)) + ram)
    cmd = [sys.argv[1], "desync", "sectors", capture, track, "1"]
    assert subprocess.check_output(cmd + ["3"]) == b"f3 wram+00801 LBA=1 FAD=151\n"
    assert subprocess.run(cmd + ["4"]).returncode == 2
    track.write_bytes(bytes(2352))
    assert subprocess.run(cmd + ["3"]).returncode == 2
