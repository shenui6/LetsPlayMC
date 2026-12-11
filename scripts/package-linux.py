"""Collect a relocatable Qt 6 directory; glibc and display drivers stay on the host."""
import argparse
import ctypes.util
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parent.parent
SYSTEM = re.compile(r"^(?:ld-linux[^/]*|lib(?:c|m|dl|rt|pthread|resolv|util|nss_[\w]+)\.so(?:\..*)?)$")


def dependencies(binary: Path, library_dir: Path) -> list[Path]:
    env = dict(os.environ, LD_LIBRARY_PATH=str(library_dir))
    result = subprocess.run(["ldd", str(binary)], env=env, text=True, capture_output=True, check=True)
    if "not found" in result.stdout:
        raise RuntimeError(f"Unresolved dependency for {binary}:\n{result.stdout}")
    return [Path(match) for match in re.findall(r"(?:=>\s*)?(/\S+)\s+\(", result.stdout)]


def package(build: Path, destination: Path) -> None:
    destination = destination.resolve()
    if not destination.is_relative_to(ROOT) or destination.exists():
        raise ValueError("Output must be a new directory inside the workspace")
    binary_dir, library_dir = destination / "bin", destination / "lib"
    binary_dir.mkdir(parents=True)
    library_dir.mkdir()
    executable = binary_dir / "LetsPlayMC"
    shutil.copy2(build / "LetsPlayMC", executable)
    frpc = build / "frpc/frpc"
    if not frpc.is_file():
        raise RuntimeError("Verified bundled FRPC is missing from build/frpc/frpc")
    shutil.copy2(frpc, binary_dir / "frpc")
    (binary_dir / "frpc").chmod(0o755)
    qtpaths = shutil.which("qtpaths6") or "/usr/lib/qt6/bin/qtpaths"
    plugins = Path(subprocess.check_output([qtpaths, "--query", "QT_INSTALL_PLUGINS"], text=True).strip())
    plugin_types = ("platforms", "imageformats", "iconengines", "styles", "tls", "networkinformation",
                    "xcbglintegrations", "wayland-graphics-integration-client", "wayland-shell-integration",
                    "wayland-decoration-client", "egldeviceintegrations")
    for category in plugin_types:
        if (plugins / category).exists():
            shutil.copytree(plugins / category, destination / "plugins" / category, symlinks=False)
    if not (destination / "plugins/platforms/libqxcb.so").exists():
        raise RuntimeError("Qt XCB platform plugin is missing")
    queue = [executable, *destination.glob("plugins/**/*.so")]
    # Qt's OpenSSL backend resolves these at runtime, so ldd alone is insufficient.
    cache = subprocess.check_output(["/sbin/ldconfig", "-p"], text=True)
    for name in ("ssl", "crypto"):
        soname = ctypes.util.find_library(name)
        found = re.search(rf"^\s*{re.escape(soname or 'missing')}\s.*=>\s+(\S+)", cache, re.MULTILINE)
        if not found:
            raise RuntimeError(f"Cannot locate OpenSSL {name}")
        queue.append(Path(found[1]))
    seen, originals, manifest = set(), set(), {}
    while queue:
        binary = queue.pop(0)
        if binary in seen:
            continue
        seen.add(binary)
        for dependency in [binary, *dependencies(binary, library_dir)]:
            if dependency.is_relative_to(destination) or SYSTEM.fullmatch(dependency.name):
                continue
            target = library_dir / dependency.name
            if target.exists():
                continue
            shutil.copy2(dependency.resolve(), target)
            originals.add(dependency)
            manifest[dependency.name] = str(dependency)
            queue.append(target)
    (binary_dir / "qt.conf").write_text("[Paths]\nPrefix=..\nPlugins=plugins\n", encoding="utf-8")
    launcher = destination / "LetsPlayMC.sh"
    launcher.write_text('''#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
export LD_LIBRARY_PATH="$HERE/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$HERE/plugins"
export QT_QPA_PLATFORM_PLUGIN_PATH="$HERE/plugins/platforms"
exec "$HERE/bin/LetsPlayMC" "$@"
''', encoding="utf-8")
    launcher.chmod(0o755)
    for filename in ("LICENSE", "README.md", "THIRD_PARTY_NOTICES.md"):
        shutil.copy2(ROOT / filename, destination / filename)
    licenses = destination / "third-party-licenses"
    licenses.mkdir()
    shutil.copy2(ROOT / "assets/FRP-LICENSE", licenses / "FRP-LICENSE.txt")
    for source in (ROOT / "assets/fonts").glob("OFL-*.txt"):
        shutil.copy2(source, licenses / source.name)
    packages = {"libtomlplusplus-dev", "libyaml-cpp-dev", "qt6-base-dev", "qt6-wayland"}
    for source in originals:
        result = subprocess.run(["dpkg-query", "-S", str(source)], text=True, capture_output=True)
        for line in result.stdout.splitlines():
            if ": /" in line:
                packages.add(line.split(": /", 1)[0].split(":", 1)[0])
    for name in packages:
        copyright_file = Path("/usr/share/doc") / name / "copyright"
        if copyright_file.exists():
            shutil.copy2(copyright_file, licenses / f"{name}-copyright.txt")
    (destination / "bundled-libraries.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    for binary in [executable, *destination.glob("plugins/**/*.so"), *library_dir.iterdir()]:
        dependencies(binary, library_dir)
    print(f"Portable application: {destination}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=Path, default=ROOT / "build")
    parser.add_argument("--output", type=Path, default=ROOT / "dist/LetsPlayMC-Linux-x86_64")
    args = parser.parse_args()
    package(args.build.resolve(), args.output)
