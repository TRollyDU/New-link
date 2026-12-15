"""Build the actual protocol and GPIO loops against the sample simulator."""
import pathlib
import subprocess
import tempfile

tests = pathlib.Path(__file__).resolve().parent
impl = tests.parent / "implement"
host = tests / "host"


def check_lengths():
    counts = {}
    for path in [tests.parent / "CMakeLists.txt", *tests.rglob("*"), *impl.rglob("*")]:
        if path.suffix not in (".c", ".h", ".inc", ".py") and path.name != "CMakeLists.txt":
            continue
        comment = "#" if path.suffix == ".py" or path.name == "CMakeLists.txt" else "//"
        lines = path.read_text(encoding="utf8").splitlines()
        counts[path] = sum(bool(s.strip()) and not s.lstrip().startswith(comment) for s in lines)
        if counts[path] > 150:
            raise SystemExit(f"{path} exceeds 150 code lines ({counts[path]})")
    largest = max(counts, key=counts.get)
    print(f"{len(counts)} files checked, largest: {largest.name} ({counts[largest]} lines)", flush=True)


check_lengths()
sources = list(impl.glob("*.c"))
sources.extend([tests / "blocks.c", *host.glob("*.c")])

with tempfile.TemporaryDirectory() as tmp:
    binary = pathlib.Path(tmp) / "link_tests.exe"
    subprocess.run([
        "gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2", "-DLINK_HOST_TEST",
        "-I", impl, "-I", tests, "-I", host, *sources, "-o", binary,
    ], check=True)
    subprocess.run([binary], check=True, timeout=30)
