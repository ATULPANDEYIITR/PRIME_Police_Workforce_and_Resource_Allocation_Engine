"""Convenience launcher for the native PRIME C++ application."""

from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path


def main() -> int:
    root = Path(__file__).resolve().parent
    cmake = shutil.which("cmake")
    if cmake is None:
        print("Error: CMake 3.20 or newer is required to build PRIME.", file=sys.stderr)
        return 2

    build_dir = root / "build"
    try:
        subprocess.run(
            [cmake, "-S", str(root), "-B", str(build_dir), "-DCMAKE_BUILD_TYPE=Release"],
            check=True,
        )
        subprocess.run([cmake, "--build", str(build_dir), "--config", "Release"], check=True)
    except subprocess.CalledProcessError as error:
        return error.returncode or 1

    executable_name = "prime.exe" if sys.platform == "win32" else "prime"
    candidates = [build_dir / executable_name, build_dir / "Release" / executable_name]
    executable = next((candidate for candidate in candidates if candidate.is_file()), None)
    if executable is None:
        print("Error: CMake did not create the PRIME executable in the expected build directory.", file=sys.stderr)
        return 1
    return subprocess.run([str(executable), *sys.argv[1:]], check=False).returncode


if __name__ == "__main__":
    raise SystemExit(main())
