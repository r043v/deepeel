"""Only newly visible, complete nonzero MODE1 and XA Form 1 payloads should be reported."""
import pathlib
import struct
import sys as _s, os as _o; _s.path.insert(0, _o.path.dirname(_o.path.abspath(__file__))); import dsy4
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    track = pathlib.Path(tmp) / "track.bin"
    capture = pathlib.Path(tmp) / "test.dsy"
    payload = bytes(range(256)) * 8
    track.write_bytes(b"".join(bytes(15) + b"\x01" + data + bytes(288)
                               for data in (bytes(2048), payload)))
    plain = bytearray(b"DSY1")
    for frame, data in enumerate((payload, payload, payload[:-1] + b"X", payload)):
        ram = bytes(2048) + b"X" + data
        plain += struct.pack("<IHB4sI", frame, 2, 4, b"wram", len(ram)) + ram
        plain += struct.pack("<B4sI", 4, b"lram", len(data)) + data
    capture.write_bytes(dsy4.wrap(bytes(plain)))
    cmd = [sys.argv[1], "desync", "sectors", capture, track, "1"]
    assert subprocess.check_output(cmd + ["3"]) == b"f3 wram+00801 LBA=1 FAD=151\n"
    assert subprocess.run(cmd + ["4"]).returncode == 2
    assert subprocess.check_output(cmd + ["3", "--domain", "lram"]) == b"f3 lram+00000 LBA=1 FAD=151\n"
    assert subprocess.run(cmd + ["3", "--domain", "absent"]).returncode == 2
    # Keep physical BIN indices across Form 2 and mismatched subheaders.
    header = bytes(15) + bytes([2])
    form1 = bytes([1, 7, 8, 0])
    form2 = bytes([1, 7, 40, 0])
    track.write_bytes(b"".join(header + sub + payload + bytes(280)
                               for sub in (form2 * 2, form1 + form2, form1 * 2)))
    assert subprocess.check_output(cmd + ["3", "--domain", "lram"]) == (
        b"f3 lram+00000 BIN=2 XA file=1 channel=7\n")
    track.write_bytes(bytes(2352))
    assert subprocess.run(cmd + ["3"]).returncode == 2
