"""Build the x64 GUI executable using Zig 0.13.0. No downloads or installation."""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

SOURCE = Path(__file__).resolve().parent
OUT = SOURCE.parent / "build" / "windows"
WARNINGS = ["-Wall", "-Wextra", "-Werror"]


def compiler():
    """Support both an official Zig binary on PATH and the ziglang Python wheel."""
    candidates = [["zig"]] if shutil.which("zig") else []
    candidates.append([sys.executable, "-m", "ziglang"])
    for zig in candidates:
        try:
            version = subprocess.check_output(zig + ["version"], text=True, stderr=subprocess.PIPE)
        except (OSError, subprocess.CalledProcessError):
            continue
        if version.strip() == "0.13.0":
            return zig + ["cc"]
    raise SystemExit("Zig 0.13.0 required. See the Windows build instructions in README.md.")


def run(args):
    subprocess.run([str(arg) for arg in args], cwd=SOURCE, check=True)


def verify(path):
    data = path.read_bytes()
    pe, = struct.unpack_from("<I", data, 60)
    optional = pe + 24
    if (data[:2] != b"MZ" or data[pe:pe+4] != b"PE\x00\x00"
            or struct.unpack_from("<H", data, pe+4)[0] != 0x8664
            or struct.unpack_from("<H", data, optional)[0] != 0x20B
            or struct.unpack_from("<H", data, optional+68)[0] != 2):
        raise ValueError("Invalid x64 Windows GUI executable")
    if ((SOURCE / "app.manifest").read_bytes() not in data
            or "VS_VERSION_INFO".encode("utf-16le") not in data):
        raise ValueError("Missing manifest or version information")
    print("PASS: x64 PE32+ GUI, manifest and version resource")


def main():
    cc = compiler()
    OUT.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=OUT) as folder:
        temp = Path(folder)
        native = os.name == "nt"
        tests = temp / ("tests.exe" if native else "tests")
        # A host compiler suffices for the platform-independent policy tests.
        host = cc if native or not shutil.which("cc") else ["cc"]
        run(host + ["-std=c11", *WARNINGS, "tests.c", "-o", tests])
        run([tests])
        resource = temp / "ui.res"
        run([sys.executable, "-B", "resources.py", resource])
        binary = temp / "NetdiskGray.exe"
        run(cc + ["-target", "x86_64-windows-gnu", "-municode", "-Os",
                  "-Wl,--subsystem,windows", "-s", "-fno-ident", *WARNINGS,
                  "NetdiskGray.c", resource, "-o", binary, "-lcomctl32", "-ldwmapi",
                  "-lole32", "-luuid", "-lshell32", "-ladvapi32", "-luser32", "-lgdi32"])
        verify(binary)
        binary.replace(OUT / binary.name)
        print("Built build/windows/NetdiskGray.exe")


if __name__ == "__main__":
    main()
