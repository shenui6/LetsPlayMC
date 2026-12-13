"""Deploy an app bundle, collect remaining Homebrew libraries and sign ad hoc."""
import argparse
import os
import platform
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parent.parent


def imports(binary: Path) -> list[str] | None:
    # Removing a framework's old signature deletes CodeResources while the
    # file traversal is queued. It is metadata, never a library dependency.
    if "_CodeSignature" in binary.parts:
        return None
    # Frameworks also contain headers and resources. Avoid invoking otool for
    # every non-Mach-O file when collecting a complete framework.
    with binary.open("rb") as source:
        if source.read(4) not in (b"\xfe\xed\xfa\xce", b"\xce\xfa\xed\xfe",
                                  b"\xfe\xed\xfa\xcf", b"\xcf\xfa\xed\xfe",
                                  b"\xca\xfe\xba\xbe", b"\xbe\xba\xfe\xca",
                                  b"\xca\xfe\xba\xbf", b"\xbf\xba\xfe\xca"):
            return None
    # The prebuilt Qt frameworks contain both Intel and Apple Silicon slices.
    arch = platform.machine()
    result = subprocess.run(["otool", "-arch", arch, "-L", str(binary)], capture_output=True, text=True)
    if result.returncode:
        return None
    identity = subprocess.run(["otool", "-arch", arch, "-D", str(binary)], capture_output=True, text=True)
    own_ids = {line.strip() for line in identity.stdout.splitlines()[1:]}
    return [dependency for line in result.stdout.splitlines()[1:]
            if (dependency := line.strip().split(" (compatibility version", 1)[0]) not in own_ids]


def package(build: Path, destination: Path, deploy_tool: Path, libarchive_prefix: Path | None = None) -> None:
    destination = destination.resolve()
    external_prefixes = ("/opt/homebrew/", "/usr/local/")
    if libarchive_prefix:
        external_prefixes += (f"{libarchive_prefix.absolute()}/", f"{libarchive_prefix.resolve()}/")
    if not destination.is_relative_to(ROOT) or destination.exists():
        raise ValueError("Output must be a new .app inside the workspace")
    destination.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(["ditto", str(build / "LetsPlayMC.app"), str(destination)], check=True)
    frpc = build / "frpc/frpc"
    if not frpc.is_file():
        raise RuntimeError("Verified bundled FRPC is missing from build/frpc/frpc")
    bundled_frpc = destination / "Contents/MacOS/frpc"
    shutil.copy2(frpc, bundled_frpc)
    bundled_frpc.chmod(0o755)
    # Homebrew shares one plugin directory across Qt modules. Deploy only the
    # Widgets app's plugins, avoiding PDF/QML/virtual-keyboard dependencies.
    qtpaths = deploy_tool.parent / "qtpaths6"
    if not qtpaths.exists():
        qtpaths = deploy_tool.parent / "qtpaths"
    plugin_root = Path(subprocess.check_output(
        [str(qtpaths), "--query", "QT_INSTALL_PLUGINS"], text=True).strip())
    plugins = []
    for group in ("platforms", "styles", "imageformats", "tls", "networkinformation"):
        for source in sorted((plugin_root / group).glob("*.dylib")):
            if source.stem in ("libqpdf", "libqsvg"):
                continue
            target = destination / "Contents/PlugIns" / group / source.name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source.resolve(), target)
            plugins.append(target)
    subprocess.run([str(deploy_tool), str(destination), "-always-overwrite", "-no-plugins",
                    *[f"-executable={p}" for p in plugins]], check=True)
    frameworks = destination / "Contents/Frameworks"
    frameworks.mkdir(parents=True, exist_ok=True)
    pending = [p for p in destination.rglob("*") if p.is_file() and not p.is_symlink()]
    seen = set()
    while pending:
        binary = pending.pop(0)
        if binary in seen:
            continue
        seen.add(binary)
        dependencies = imports(binary)
        if dependencies is None:
            continue
        binary.chmod(binary.stat().st_mode | 0o200)
        # install_name_tool invalidates the previous signature; re-sign the final bundle.
        subprocess.run(["codesign", "--remove-signature", str(binary)], capture_output=True)
        for dependency in dependencies:
            if not dependency.startswith(external_prefixes):
                continue
            source = Path(dependency)
            if ".framework/" in dependency:
                index = next(i for i, part in enumerate(source.parts) if part.endswith(".framework"))
                original_framework = Path(*source.parts[:index + 1])
                bundled_framework = frameworks / original_framework.name
                target = bundled_framework.joinpath(*source.parts[index + 1:])
                if not bundled_framework.exists():
                    subprocess.run(["ditto", str(original_framework), str(bundled_framework)], check=True)
                    pending.extend(p for p in bundled_framework.rglob("*") if p.is_file() and not p.is_symlink())
                if not target.exists():
                    raise RuntimeError(f"Framework binary is missing: {target}")
                target.chmod(target.stat().st_mode | 0o200)
                subprocess.run(["install_name_tool", "-id", f"@rpath/{target.relative_to(frameworks)}", str(target)], check=True)
            else:
                target = frameworks / source.name
                if not target.exists():
                    shutil.copy2(source.resolve(), target)
                    target.chmod(target.stat().st_mode | 0o200)
                    subprocess.run(["install_name_tool", "-id", f"@rpath/{target.name}", str(target)], check=True)
                    pending.append(target)
            relative = os.path.relpath(target, binary.parent)
            subprocess.run(["install_name_tool", "-change", dependency, f"@loader_path/{relative}", str(binary)], check=True)
    for binary in seen:
        dependencies = imports(binary)
        if dependencies and any(p.startswith(external_prefixes) for p in dependencies):
            raise RuntimeError(f"Non-portable dependency remains in {binary}")
        for dependency in dependencies or []:
            for prefix, base in (("@rpath/", frameworks), ("@loader_path/", binary.parent),
                                 ("@executable_path/", destination / "Contents/MacOS")):
                if dependency.startswith(prefix):
                    resolved = (base / dependency[len(prefix):]).resolve()
                    if not resolved.is_relative_to(destination) or not resolved.is_file():
                        raise RuntimeError(f"Dependency is not bundled: {binary}: {dependency}")
    resources = destination / "Contents/Resources"
    licenses = resources / "third-party-licenses"
    licenses.mkdir(parents=True, exist_ok=True)
    shutil.copy2(ROOT / "assets/FRP-LICENSE", licenses / "FRP-LICENSE.txt")
    for filename in ("LICENSE", "README.md", "THIRD_PARTY_NOTICES.md"):
        shutil.copy2(ROOT / filename, resources / filename)
    for source in (ROOT / "assets/fonts").glob("OFL-*.txt"):
        shutil.copy2(source, licenses / source.name)
    if libarchive_prefix:
        archive_license = libarchive_prefix / "share/licenses/libarchive/COPYING"
        if archive_license.is_file():
            shutil.copy2(archive_license, licenses / "libarchive-COPYING.txt")
    for formula in ("qtbase", "libarchive", "tomlplusplus", "yaml-cpp", "openssl@3", "pcre2", "zstd", "xz", "lz4", "brotli", "double-conversion", "harfbuzz", "freetype", "libpng"):
        result = subprocess.run(["brew", "--prefix", formula], capture_output=True, text=True)
        if result.returncode:
            continue
        prefix = Path(result.stdout.strip())
        sources = [p for pattern in ("LICENSE*", "COPYING*", "NOTICE*", "share/licenses/**/*", "share/qt/licenses/**/*") for p in prefix.glob(pattern) if p.is_file()]
        for index, source in enumerate(sources):
            target = licenses / formula
            target.mkdir(exist_ok=True)
            shutil.copy2(source, target / f"{index}-{source.name}")
    subprocess.run(["codesign", "--force", "--deep", "--sign", "-", str(destination)], check=True)
    subprocess.run(["codesign", "--verify", "--deep", "--strict", str(destination)], check=True)
    print(f"Portable application: {destination}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=Path, default=ROOT / "build")
    parser.add_argument("--output", type=Path, default=ROOT / "dist/LetsPlayMC.app")
    parser.add_argument("--deploy-tool", type=Path, required=True)
    parser.add_argument("--libarchive-prefix", type=Path)
    args = parser.parse_args()
    package(args.build.resolve(), args.output, args.deploy_tool, args.libarchive_prefix)
