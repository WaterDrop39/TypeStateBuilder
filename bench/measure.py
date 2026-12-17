"""Linux + GCC 复测。python3 bench/measure.py [轮数]，只在临时目录中写入编译产物。"""
import os
from pathlib import Path
import shutil
import statistics
import subprocess
import sys
import tempfile
import time

BENCH = Path(__file__).resolve().parent
ROOT = BENCH.parent
CXX = os.environ.get("CXX", "g++")
N = int(sys.argv[1]) if len(sys.argv) > 1 else 5
if N < 1:
    raise SystemExit("轮数必须为正")
print(subprocess.check_output([CXX, "--version"], text=True).splitlines()[0], flush=True)
print("rounds", N, "compile flags -std=c++20 -O2 -c", flush=True)
print("source version all_classes typestate_builder_classes median_ms peak_RSS_MiB_median obj_bytes", flush=True)


def timed(cmd):
    start = time.perf_counter()
    with subprocess.Popen(cmd) as p:
        _, status, usage = os.wait4(p.pid, 0)
        p.returncode = os.waitstatus_to_exitcode(status)
        if p.returncode:
            raise subprocess.CalledProcessError(p.returncode, cmd)
    return (time.perf_counter() - start) * 1000, usage.ru_maxrss / 1024


def measure(source, directory):
    file = directory / source.name
    shutil.copyfile(source, file)
    versions = {"old": ["-I", str(BENCH / "baseline")], "inline": ["-I", str(ROOT / "include")]}
    if file.name == "movement.cpp":
        versions["stable"] = ["-I", str(ROOT / "include"), "-DTEST_STABLE"]
    results, commands, times, sizes = {}, {}, {}, {}
    for v, opts in versions.items():
        exe = directory / v
        obj = directory / (v + ".o")
        dump = directory / "classes.txt"
        cmd = [CXX, "-std=c++20", *opts, str(file)]
        subprocess.run(cmd + ["-fsyntax-only", "-fdump-lang-class=" + str(dump)], check=True)
        names = [s for s in dump.read_text().splitlines() if s.startswith("Class ")]
        results[v] = (len(names), sum(s.startswith("Class typestate_builder::") for s in names))
        commands[v] = cmd + ["-O2", "-c", "-o", str(obj)]
        times[v] = []
        # 每种情况先预热一次，同时校验输出。
        subprocess.run(commands[v], check=True)
        sizes[v] = obj.stat().st_size
        subprocess.run([CXX, str(obj), "-o", str(exe)], check=True)
        output = subprocess.check_output([str(exe)], text=True)
        if output:
            print(v, output.strip(), flush=True)
        dump.unlink()
    order = list(versions)
    for i in range(N):
        for v in order:
            times[v].append(timed(commands[v]))
        order = order[1:] + order[:1]
    for v in versions:
        ms, mib = (statistics.median(column) for column in zip(*times[v]))
        print(file.name, v, *results[v], round(ms, 1), round(mib, 1), sizes[v], flush=True)


with tempfile.TemporaryDirectory() as work:
    directory = Path(work)
    shutil.copyfile(ROOT / "examples" / "cuboid.hpp", directory / "cuboid.hpp")
    for unit in (BENCH / "movement.cpp", ROOT / "tests" / "builder_tests.cpp", ROOT / "tests" / "nested_tests.cpp"):
        measure(unit, directory)
