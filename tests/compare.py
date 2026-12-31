"""Run after staging. Requires Wine, the sibling CLI tools and sine005.wav."""
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor

root = Path(__file__).resolve().parents[1]
os.chdir(root)
os.environ.setdefault("WINEDEBUG", "-all")


def win(path):
    return "Z:" + str(path.resolve()).replace("/", "\\")


def run(*args):
    result = subprocess.run(["wine", *args], stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, timeout=60)
    if result.returncode or b"failed" in result.stdout:
        raise RuntimeError(args, result.stdout)
    return result.stdout


def compare(case):
    bits, index, changed = case
    name = ["WowHd", "Hp360", "TsHd", "TsXt", "WowXt"][index]
    ref_bits = 32 if index == 4 else bits
    cli = f"../cli/bin/Srs{name}{ref_bits}.exe"
    probe = [f"build/tests/clap_probe{bits}.exe", "--plugin",
             win(root / f"dist/win{bits}/SRSWOW-Wrapper.clap"), "--process"]
    extra = ["--mode", "block", "--set", "TruSurroundMode=5"] if index == 3 else []
    opts = ["--set", "InputGain=3" if index == 3 else "InputGain=0.25"] if changed else []
    source = win(root.parent / "sine005.wav")
    with tempfile.TemporaryDirectory(dir=root / "build") as folder:
        reference, actual = (Path(folder) / n for n in ("ref.wav", "actual.wav"))
        run(cli, source, win(reference), "--float", "--no-clip", *extra, *opts)
        args = ["--in", source, "--out", win(actual)]
        state = win(Path(folder) / "state.txt")
        log = run(*probe, "--engine", str(index), *args, *opts, "--state-out", state)
        assert b"status: Loaded" in log, log
        data = actual.read_bytes()
        expected = reference.read_bytes()
        assert data[:44] == expected[:44] and len(data) == len(expected) > 44
        def samples(buf):
            return struct.iter_unpack("<f", buf[44:])
        error = max(abs(x-y) for (x,), (y,) in zip(samples(data), samples(expected)))
        if changed:
            run(*probe, *args, "--state-in", state, "--in-place")
            assert data == actual.read_bytes(), case
        print(bits, name, "gain" if changed else "default", "max error", error, flush=True)
        return error <= 1e-6


with ThreadPoolExecutor(4) as pool:
    # Engine 4 (COM_WOWXT) is disabled.
    results = list(pool.map(compare, [(b, i, c) for b in (32, 64)
                                      for i in range(4) for c in (False, True)]))
assert all(results)
