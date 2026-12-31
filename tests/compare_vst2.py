"""Run after staging. Requires the sibling CLI tools and sine005.wav.

Works natively on Windows (os.name == "nt") and via Wine elsewhere.
"""
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor

root = Path(__file__).resolve().parents[1]
os.chdir(root)
native = os.name == "nt"
if not native:
    os.environ.setdefault("WINEDEBUG", "-all")


def win(path):
    if native:
        return str(Path(path).resolve())
    return "Z:" + str(Path(path).resolve()).replace("/", "\\")


def exe(path):
    return win(path)


def run(*args):
    args = [str(a) for a in args]
    if not native:
        args = ["wine", *args]
    result = subprocess.run(args, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, timeout=120)
    if result.returncode or b"FAIL:" in result.stdout:
        raise RuntimeError(args, result.returncode, result.stdout)
    return result.stdout


def compare(case):
    bits, index, changed = case
    name = ["WowHd", "Hp360", "TsHd", "TsXt"][index]
    cli = root.parent / f"cli/bin/Srs{name}{bits}.exe"
    probe = root / f"build/tests/vst2_probe{bits}.exe"
    plugin = root / f"dist/win{bits}/SRSWOW-Wrapper.dll"
    extra = ["--mode", "block", "--set", "TruSurroundMode=5"] if index == 3 else []
    opts = ["--set", "InputGain=3" if index == 3 else "InputGain=0.25"] if changed else []
    source = root.parent / "sine005.wav"
    with tempfile.TemporaryDirectory(dir=root / "build") as folder:
        folder = Path(folder)
        reference, actual = folder / "ref.wav", folder / "actual.wav"
        run(exe(cli), win(source), win(reference), "--float", "--no-clip", *extra, *opts)
        args = [win(probe), "--plugin", win(plugin), "--process",
                "--in", win(source), "--out", win(actual),
                "--engine", str(index), *opts]
        state = folder / "state.txt"
        run(*args, "--state-out", win(state))
        data = actual.read_bytes()
        expected = reference.read_bytes()
        assert data[:44] == expected[:44] and len(data) == len(expected) > 44

        def samples(buf):
            return struct.iter_unpack("<f", buf[44:])

        error = max(abs(x - y) for (x,), (y,) in zip(samples(data), samples(expected)))
        if changed:
            reload_args = [win(probe), "--plugin", win(plugin), "--process",
                           "--in", win(source), "--out", win(actual),
                           "--state-in", win(state), "--in-place"]
            run(*reload_args)
            assert data == actual.read_bytes(), case
        print(bits, "VST2", name, "gain" if changed else "default", "max error", error,
              flush=True)
        return error <= 1e-6


with ThreadPoolExecutor(4) as pool:
    # Engine 4 (COM_WOWXT) is disabled.
    results = list(pool.map(compare, [(b, i, c) for b in (32, 64)
                                      for i in range(4) for c in (False, True)]))
assert all(results)
