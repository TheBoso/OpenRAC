#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 the OpenRAC contributors
"""Builds Up Your Arsenal and its two mods from this checkout, and puts them in a play folder (Windows).

    python mods/sandbox/tools/build_and_install.py C:/Games/OpenRAC-play [--on-battery] [--no-install-deps]

For a second computer that has the repository and a play folder: after a pull, this is all it takes to have there
what the first one has. The play folder keeps its own disc, levels, saves and challenges; only the game's programs
and the two mods are replaced, and the ones before them are kept in its "previous" folder.

    game/       the game's programs                                  (replaced)
    mods/       annihilation-creator, sandbox and plugins.json       (the two mods replaced)
    data/       the extracted disc, with iso_data/rac3/disc.iso      (read)

What is missing to build with (Clang, CMake, Ninja, the Windows SDK) is installed through WinGet first; Windows asks
for permission. The first build takes an hour or more. One that was stopped goes on where it was.
"""

import argparse
import ctypes
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))

import build_port_tools as tools  # noqa: E402
from openrac_common import background  # noqa: E402

GAME = "rac3-pal"
PROGRAMS = (f"openrac-{GAME}.exe", "openrac-shaders.dll", "openrac-shader-compiler.exe")
MODS = ("annihilation-creator", "sandbox")
SDK = "Microsoft.WindowsSDK.10.0.26100"
# Memory one compile may need, so that a computer with little free does not start to swap.
GIB_A_COMPILE = 0.5


class Stop(Exception):
    """Why it cannot go on, worded for the person who started it."""


def say(text: str) -> None:
    print(text, flush=True)


def on_battery() -> bool:
    class Power(ctypes.Structure):
        _fields_ = [("line", ctypes.c_ubyte), ("flag", ctypes.c_ubyte), ("percent", ctypes.c_ubyte),
                    ("saver", ctypes.c_ubyte), ("left", ctypes.c_uint32), ("full", ctypes.c_uint32)]

    power = Power()
    return bool(ctypes.windll.kernel32.GetSystemPowerStatus(ctypes.byref(power))) and power.line == 0


def free_memory_gib() -> float:
    class Memory(ctypes.Structure):
        _fields_ = [("size", ctypes.c_uint32), ("load", ctypes.c_uint32)] + [
            (name, ctypes.c_uint64) for name in ("total", "free", "page_total", "page_free", "own", "own_free", "more")]

    memory = Memory(size=ctypes.sizeof(Memory))
    if not ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(memory)):
        return 4.0
    return memory.free / 2**30


def in_use(program: Path) -> bool:
    """Whether a running program holds the file: Windows then refuses to open it for writing."""
    if not program.is_file():
        return False
    try:
        with program.open("r+b"):
            return False
    except PermissionError:
        return True


def has_windows_sdk() -> bool:
    base = Path(os.environ.get("PROGRAMFILES(X86)") or r"C:\Program Files (x86)") / "Windows Kits" / "10"
    return any((base / "Lib" / folder.parent.name / "um" / "x64" / "kernel32.lib").is_file()
               for folder in base.glob("Include/*/um"))


def run(command: list, env: dict | None = None) -> None:
    say("> " + subprocess.list2cmdline([str(part) for part in command]))
    status = subprocess.run([str(part) for part in command], cwd=ROOT, env=env).returncode
    if status != 0:
        raise Stop(f"{Path(str(command[0])).name} stopped with exit code {status}: see its lines above.")


def find_tools(install: bool) -> tuple[dict, Path, Path, Path, Path]:
    """The build's environment, CMake, Ninja, Clang and Clang++, each installed when it is missing."""
    if not has_windows_sdk():
        missing = tools.MissingTool("The Windows SDK was not found.", SDK)
        if not install:
            raise missing
        tools.install_windows_tool(missing)
    asked = set()
    while True:
        try:
            studio = tools.find_visual_studio()
            path = tools.windows_path()
            cmake = tools.find_cmake({}, path)
            ninja = tools.find_program("ninja", path)
            if ninja is None:
                raise tools.MissingTool(tools.NO_NINJA, "Ninja-build.Ninja")
            env = tools.msvc_environment(studio)
            clang, clangxx = tools.find_clang(env, studio)
            return env, cmake, ninja, clang, clangxx
        except tools.MissingTool as missing:
            if not install or missing.package in asked:
                raise
            asked.add(missing.package)
            tools.install_windows_tool(missing)


def build(disc: Path, env: dict, cmake: Path, ninja: Path, clang: Path, clangxx: Path) -> dict[str, Path]:
    """Builds the game and the mods. Returns each mod's folder as its build laid it out."""
    run([sys.executable, "tools/sources.py", "init"])
    env.setdefault("OPENRAC_BUILD_JOBS", str(min(background.cpu_budget(),
                                                 max(2, int(free_memory_gib() / GIB_A_COMPILE)))))
    say(f"Building the game, {env['OPENRAC_BUILD_JOBS']} files at a time.")
    # It sets Visual Studio's environment up itself, and a second time over makes PATH too long for cmd.
    plain = dict(os.environ, OPENRAC_BUILD_JOBS=env["OPENRAC_BUILD_JOBS"])
    # The translator of the decompilation looks for clang on PATH.
    plain["PATH"] = os.pathsep.join([str(clang.parent), plain.get("PATH", "")])
    run([sys.executable, "tools/build_port.py", GAME, "--disc", disc], plain)
    laid_out = {}
    for mod in MODS:
        folder = ROOT / "port" / "build" / "mods" / mod
        run([cmake, "-S", ROOT / "mods" / mod, "-B", folder, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
             f"-DCMAKE_MAKE_PROGRAM={ninja.as_posix()}", f"-DCMAKE_C_COMPILER={clang.as_posix()}",
             f"-DCMAKE_CXX_COMPILER={clangxx.as_posix()}"], env)
        run([cmake, "--build", folder, "--parallel", env["OPENRAC_BUILD_JOBS"]], env)
        # The build names the folder after its target, which need not be the mod's id.
        laid_out[mod] = next((manifest.parent for manifest in folder.glob("package/*/openrac-mod.json")), folder)
    return laid_out


def replace_folder(new: Path, old: Path, kept: Path) -> None:
    """Puts a copy of `new` at `old`; what was there goes to `kept`."""
    fresh = old.with_name(old.name + ".new")
    shutil.rmtree(fresh, ignore_errors=True)
    shutil.copytree(new, fresh)
    if old.exists():
        kept.parent.mkdir(parents=True, exist_ok=True)
        old.rename(kept)
    fresh.rename(old)


def install(play: Path, mods: dict[str, Path]) -> None:
    built = ROOT / "port" / "build" / "release"
    sources = [built / name for name in PROGRAMS] + [folder / "openrac-mod.json" for folder in mods.values()]
    for source in sources:
        if not source.is_file():
            raise Stop(f"The build did not make {source}.")
    if in_use(play / "game" / PROGRAMS[0]):
        raise Stop("The game is running. Close it and start this again: what is built stays built.")
    previous = play / "previous"
    shutil.rmtree(previous, ignore_errors=True)
    (previous / "game").mkdir(parents=True)
    for name in PROGRAMS:
        target = play / "game" / name
        fresh = target.with_name(name + ".new")
        shutil.copy2(built / name, fresh)
        if target.exists():
            target.rename(previous / "game" / name)
        fresh.rename(target)
    for mod, folder in mods.items():
        replace_folder(folder, play / "mods" / mod, previous / "mods" / mod)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("play", type=Path, help="the play folder")
    parser.add_argument("--on-battery", action="store_true", help="build although the computer is not plugged in")
    parser.add_argument("--no-install-deps", action="store_true", help="say what is missing, install nothing")
    args = parser.parse_args()
    if sys.platform != "win32":
        parser.error("this is for Windows")
    play = args.play.resolve()
    disc = play / "data" / "iso_data" / "rac3" / "disc.iso"
    try:
        for needed in (play / "game", play / "mods" / "plugins.json", disc):
            if not needed.exists():
                raise Stop(f"{play} is not a whole play folder: {needed} is missing.")
        if in_use(play / "game" / PROGRAMS[0]):
            raise Stop("The game is running. Close it first.")
        if on_battery() and not args.on_battery:
            raise Stop("The computer is on battery. Plug it in first: the first build takes an hour or more.")
        background.lower_priority()
        env, cmake, ninja, clang, clangxx = find_tools(not args.no_install_deps)
        mods = build(disc, env, cmake, ninja, clang, clangxx)
        install(play, mods)
    except (Stop, tools.BuildError, OSError) as error:
        print(f"\nStopped: {error}", file=sys.stderr, flush=True)
        return 1
    say("\nReady in " + str(play))
    for mod in MODS:
        manifest = json.loads((play / "mods" / mod / "openrac-mod.json").read_text(encoding="utf-8"))
        say(f"  {manifest['name']} {manifest['version']}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
