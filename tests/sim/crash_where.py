"""Names the functions behind the places omni_hook_sim prints when it crashes.

    python tests/sim/crash_where.py build/uya_movement.dll 6ef1a 35a5d ...

Each argument is a place in the library as printed ("uya_movement.dll +0x6ef1a" -> 6ef1a). Needs
objdump and nm on the PATH (C:\\msys64\\mingw64\\bin on the Windows build PC).
"""
import bisect
import re
import subprocess
import sys


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    library = sys.argv[1]
    header = subprocess.run(["objdump", "-p", library], capture_output=True, text=True, check=True).stdout
    base = int(re.search(r"ImageBase\s+([0-9a-f]+)", header).group(1), 16)
    symbols = []
    for line in subprocess.run(["nm", "-n", "-C", library], capture_output=True, text=True, check=True).stdout.splitlines():
        found = re.match(r"([0-9a-f]+) [tT] (.+)", line)
        if found:
            symbols.append((int(found.group(1), 16), found.group(2)))
    starts = [at for at, _ in symbols]
    for place in sys.argv[2:]:
        at = base + int(place.replace("+", ""), 16)
        i = bisect.bisect_right(starts, at) - 1
        print(f"{place:>8}  {symbols[i][1] if i >= 0 else '?'} +0x{at - symbols[i][0] if i >= 0 else 0:x}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
