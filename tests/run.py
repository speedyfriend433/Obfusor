"""Compile the standalone header and exercise its public API. No third-party packages."""

import argparse
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
WARNINGS = ["-Wall", "-Wextra", "-Werror", "-Wpedantic", "-Wconversion", "-Wshadow"]


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def test(args, tmp):
    # Tests can see only the copied header on this include path.
    shutil.copyfile(ROOT / "obfusor.h", tmp / "obfusor.h")
    compiler = shlex.split(args.cxx)
    version = subprocess.check_output([*compiler, "--version"], text=True).splitlines()[0]
    print(version, flush=True)
    clang = "clang" in version.lower()
    common = [*compiler, *WARNINGS, "-I", str(tmp)]
    exe = tmp / "app"

    def build(source, *flags, std=14, run_args=()):
        cmd = [*common, f"-std=c++{std}", *flags, str(source), "-o", str(exe)]
        subprocess.run(cmd, check=True)
        return subprocess.check_output([str(exe), *run_args])

    demo = ROOT / "examples" / "demo.cpp"
    require(build(demo, "-O2", run_args=["compact"]) == b"Project settings (2500 ms)\ncompact\n",
            "C++ example output")
    require(subprocess.check_output([str(exe), "other"]) == b"Project settings (2500 ms)\n",
            "mismatched input")

    runtime = HERE / "runtime.cpp"
    build(runtime, "-pthread", "-O0", "-fno-elide-constructors")
    build(runtime, "-pthread", "-O2", "-funsigned-char", "-fno-exceptions", "-fno-rtti",
          "-DOBFUSOR_SEED=0x927010B65ADC1AB7ULL")
    standards = [14, 17, 20, 23] if args.full else [14]
    for std in standards:
        build(runtime, "-pthread", "-O3", std=std)
        print(f"  C++{std} round trips, ownership and threads passed", flush=True)

    if args.sanitize:
        build(runtime, "-pthread", "-O1", "-g", "-fsanitize=address,undefined",
              "-fno-omit-frame-pointer", "-fno-sanitize-recover=all", std=standards[-1])
        print("  AddressSanitizer and UndefinedBehaviorSanitizer passed", flush=True)

    # Share the same inline definition between two separately compiled files.
    (tmp / "shared.h").write_text(
        '#include "obfusor.h"\ninline const auto& label() { return OBFUSOR_STORE("Window"); }\n')
    (tmp / "one.cpp").write_text(
        '#include "shared.h"\nconst void* other() { return &label(); }\n')
    (tmp / "two.cpp").write_text(
        '#include "shared.h"\nconst void* other();\n'
        'int main() { return other() != &label() || !label().matches("Window", 6); }\n')
    build(tmp / "two.cpp", "-O2", str(tmp / "one.cpp"))

    # These all must fail even with warnings disabled.
    bad = [
        'auto p = OBFUSOR("temporary").c_str();',
        'auto p = OBFUSOR("temporary").data();',
        'auto x = OBFUSOR("a"); auto copy = x;',
        'static constexpr char data[] = {65, 66}; auto p = OBFUSOR(data);',
        'static constexpr const char* ptr = "pointer"; auto p = OBFUSOR(ptr);',
        'int f(int x) { return OBFUSOR(x); }',
        'auto n = OBFUSOR(2.5);',
    ]
    def reject(source, std=14, flag="-w"):
        result = subprocess.run([*common, flag, f"-std=c++{std}", "-fsyntax-only", "-x", "c++", "-"],
                                input='#include "obfusor.h"\n' + source + "\n",
                                text=True, capture_output=True)
        require(result.returncode > 0 and "error:" in result.stderr, f"Expected rejection of {source}")

    for source in bad:
        reject(source)
    if args.full:
        reject('auto v = OBFUSOR("temp").view();', std=17)
        if clang:
            reject('const char* f() { auto s = OBFUSOR("local"); return s.c_str(); }',
                   flag="-Werror=return-stack-address")
    print("  Shared headers and compile-time misuse checks passed", flush=True)

    fixture = HERE / "artifact.cpp"
    reference = build(fixture, "-O0", "-DPLAIN_CONTROL")
    samples = reference.split(b"\n")
    control = exe.read_bytes()
    require(len(samples) == 6 and len(samples[-1]) == 8 and all(s and s in control for s in samples),
            "The plain control must contain every probe")
    modes = [["-O0"], ["-O2"]]
    if args.lto:
        modes.append(["-O3", "-flto"])
    if args.full:
        modes += [["-Os"], ["-O3", "-DOBFUSOR_SEED=42"]]
    for flags in modes:
        actual = build(fixture, *flags)
        require(actual == reference, f"Output changed with {flags}")
        artifact = exe.read_bytes()
        for sample in samples:
            require(sample not in artifact, f"Found {sample!r} in a wrapped build with {flags}")
    print(f"  Five strings and a 64-bit number checked in {len(modes)} build modes", flush=True)

    if sys.platform == "darwin" and clang:
        for std in standards:
            for arc in ("-fobjc-arc", "-fno-objc-arc"):
                output = build(HERE / "foundation.mm", arc, "-O2", "-framework", "Foundation", std=std)
                require(output == "Foundation sample 4fc6198e · 설정\n".encode(), "NSString round trip")
                require(output[:-1] not in exe.read_bytes(), "Found Objective-C++ sample in executable")
        output = build(ROOT / "examples" / "demo.mm", "-O2", "-fobjc-arc", "-framework", "Foundation")
        require(output == "Project settings · 설정\n".encode(), "Objective-C++ example output")
        print("  Objective-C++ Foundation tests with and without ARC passed", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default=os.environ.get("CXX", "c++"), help="C++ driver (Clang or GCC)")
    parser.add_argument("--full", action="store_true", help="also check C++17/20/23 and extra optimizations")
    parser.add_argument("--sanitize", action="store_true", help="test with ASan and UBSan")
    parser.add_argument("--lto", action="store_true", help="test link-time optimization")
    with tempfile.TemporaryDirectory(prefix="obfusor-") as folder:
        test(parser.parse_args(), Path(folder))
    print("All checks passed.")
