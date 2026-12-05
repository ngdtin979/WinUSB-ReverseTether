import argparse
import os
import shutil
import subprocess
import sys
REPO_DIR = os.path.dirname(os.path.abspath(__file__))
BIN_DIR = os.path.join(REPO_DIR, "bin")
def find_compiler(requested):
    if requested == "g++":
        found = shutil.which("g++")
        if found:
            return ("g++", found)
        fallback = r"C:\tools\w64devkit\bin\g++.exe"
        if os.path.isfile(fallback):
            return ("g++", fallback)
        raise RuntimeError("g++ compiler was not found.")
    if requested == "cl":
        found = shutil.which("cl")
        if found:
            return ("cl", found)
        raise RuntimeError("MSVC cl.exe compiler was not found in PATH.")
    for candidate in ("g++", "cl"):
        found = shutil.which(candidate)
        if found:
            return (candidate, found)
    fallback = r"C:\tools\w64devkit\bin\g++.exe"
    if os.path.isfile(fallback):
        return ("g++", fallback)
    raise RuntimeError("No supported C++ compiler (g++ or cl) found.")
def run_command(command):
    print("[build] " + " ".join(command))
    completed = subprocess.run(command, cwd=REPO_DIR)
    if completed.returncode != 0:
        sys.exit(completed.returncode)
def compile_target(compiler_kind, compiler_path, source_files, output_exe):
    include_dir = os.path.join(REPO_DIR, "include")
    if compiler_kind == "g++":
        command = [
            compiler_path,
            "-std=c++17",
            "-O2",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-pedantic",
            "-I" + include_dir,
        ] + source_files + ["-o", output_exe, "-lws2_32"]
        run_command(command)
    else:
        object_dir = os.path.join(REPO_DIR, "build")
        os.makedirs(object_dir, exist_ok=True)
        command = [
            compiler_path,
            "/nologo",
            "/std:c++17",
            "/O2",
            "/W4",
            "/WX",
            "/EHsc",
            "/D_CRT_SECURE_NO_WARNINGS",
            "/I" + include_dir,
            "/Fo" + object_dir + "\\",
        ] + source_files + ["/Fe:" + output_exe, "ws2_32.lib"]
        run_command(command)
def main():
    parser = argparse.ArgumentParser(description="Build and test WinUSB-ReverseTether")
    parser.add_argument("--compiler", choices=["auto", "g++", "cl"], default="auto")
    parser.add_argument("--skip-tests", action="store_true")
    arguments = parser.parse_args()
    os.makedirs(BIN_DIR, exist_ok=True)
    compiler_kind, compiler_path = find_compiler(arguments.compiler)
    print(f"[info] Using compiler {compiler_kind}: {compiler_path}")
    core_sources = [
        os.path.join(REPO_DIR, "src", "protocol_parser.cpp"),
        os.path.join(REPO_DIR, "src", "adb_bridge.cpp"),
        os.path.join(REPO_DIR, "src", "tunnel_server.cpp"),
    ]
    app_exe = os.path.join(BIN_DIR, "UsbReverseTether.exe")
    test_exe = os.path.join(BIN_DIR, "test_reverse_tether.exe")
    compile_target(compiler_kind, compiler_path, core_sources + [os.path.join(REPO_DIR, "src", "main.cpp")], app_exe)
    compile_target(compiler_kind, compiler_path, core_sources + [os.path.join(REPO_DIR, "tests", "test_reverse_tether.cpp")], test_exe)
    if not arguments.skip_tests:
        run_command([test_exe])
if __name__ == "__main__":
    main()
