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
def compile_target(compiler_kind, compiler_path, target_name, source_files, output_exe, gui_subsystem=False):
    include_dir = os.path.join(REPO_DIR, "include")
    if compiler_kind == "g++":
        libraries = ["-lws2_32", "-luser32", "-lgdi32", "-lcomctl32"] if gui_subsystem else ["-lws2_32"]
        flags = ["-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-pedantic", "-static"]
        if gui_subsystem:
            flags.append("-mwindows")
        command = [compiler_path] + flags + ["-I" + include_dir] + source_files + ["-o", output_exe] + libraries
        run_command(command)
    else:
        object_dir = os.path.join(REPO_DIR, "build", target_name)
        os.makedirs(object_dir, exist_ok=True)
        libraries = ["ws2_32.lib", "user32.lib", "gdi32.lib", "comctl32.lib"] if gui_subsystem else ["ws2_32.lib"]
        linker_flags = ["/link", "/SUBSYSTEM:WINDOWS"] + libraries if gui_subsystem else ["/link"] + libraries
        command = [
            compiler_path,
            "/nologo",
            "/std:c++17",
            "/O2",
            "/W4",
            "/WX",
            "/EHsc",
            "/MT",
            "/D_CRT_SECURE_NO_WARNINGS",
            "/I" + include_dir,
            "/Fo" + object_dir + "\\",
        ] + source_files + ["/Fe:" + output_exe] + linker_flags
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
    cli_exe = os.path.join(BIN_DIR, "UsbReverseTether.exe")
    gui_exe = os.path.join(BIN_DIR, "UsbReverseTetherGUI.exe")
    test_exe = os.path.join(BIN_DIR, "test_reverse_tether.exe")
    compile_target(compiler_kind, compiler_path, "cli", core_sources + [os.path.join(REPO_DIR, "src", "main.cpp")], cli_exe, False)
    compile_target(compiler_kind, compiler_path, "gui", core_sources + [os.path.join(REPO_DIR, "src", "gui_main.cpp")], gui_exe, True)
    compile_target(compiler_kind, compiler_path, "tests", core_sources + [os.path.join(REPO_DIR, "tests", "test_reverse_tether.cpp")], test_exe, False)
    if not arguments.skip_tests:
        run_command([test_exe])
if __name__ == "__main__":
    main()
