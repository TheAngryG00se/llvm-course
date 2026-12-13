import subprocess
import sys
import tempfile
from pathlib import Path


TESTS = {
    "color.rd": [
        "0 0 ff000000", "0 1 ffffffff", "0 2 ff000000", "0 3 ff235f9b",
        "0 4 00000005",
    ],
    "fields.rd": [
        "0 0 00000000", "0 1 00000001", "0 2 00000002",
        "1 0 0000000a", "1 1 0000000b", "1 2 0000000c",
        "2 0 00000002", "2 1 0000000a", "flush",
    ],
    "control.rd": [
        "0 0 fffffffe", "1 0 0000000b", "0 1 00000008", "0 2 00000017",
        "0 3 00000000", "0 4 00000063", "0 5 00000000",
    ],
}

INVALID = [
    ("fn app() { let x: u32 = 1 }", "expected ';'"),
    ("field A: f32[0, 2]; fn app() {}", "dimension must be positive"),
    ("const C: u32[2] = [1]; fn app() {}", "initializer length"),
    ("const C: u32[1] = [1]; fn app() { C[0] = 2; }", "read-only"),
    ("field A: f32[2, 3]; fn app() { A[0.0, 0] = 0.0; }", "expected u32, got f32"),
    ("field A: f32[2, 3]; fn app() { A[0] = 0.0; }", "expected 2 indices"),
    ("fn app() { if 1 {} }", "expected bool, got u32"),
    ("fn app() { for s in 0..8 { s = 2; } }", "read-only"),
    ("fn app() { put_pixel(0, 1); }", "expected 3 arguments"),
    ("fn app() { let x: u32 = 4294967296; }", "integer literal out of range"),
    ("fn f() -> u32 {} fn app() {}", "without returning a value"),
    ("fn app(a: u32) {}", "entry point must have signature fn app()"),
    ("fn other() {}", "expected an entry point fn app()"),
]


def run(*args, check=True):
    return subprocess.run(args, text=True, capture_output=True, check=check, timeout=60)


def main(test_jit, app_jit, native_app, app_source):
    for name, expected in TESTS.items():
        path = Path(__file__).with_name(name)
        actual = run(test_jit, path).stdout.splitlines()
        if actual != expected:
            raise SystemExit(f"{name}\nexpected {expected!r}\nactual   {actual!r}")
        print(f"{name} OK", flush=True)

    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "invalid.rd"
        for source, diagnostic in INVALID:
            path.write_text(source)
            result = run(test_jit, "--no-run", path, check=False)
            if result.returncode != 1 or diagnostic not in result.stderr:
                raise SystemExit(f"{source}\nexpected {diagnostic!r}\nactual   {result}")
    print(f"{len(INVALID)} diagnostic cases OK", flush=True)

    native = run(native_app).stdout.strip()
    compiled = run(app_jit, app_source).stdout.strip()
    print(f"Gray–Scott C:   {native}\nGray–Scott JIT: {compiled}")
    if not native.startswith("frames=12 hash=") or native != compiled:
        raise SystemExit("Gray–Scott pixel hash mismatch")


if __name__ == "__main__":
    main(*sys.argv[1:])
