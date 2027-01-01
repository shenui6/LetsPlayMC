"""Validate all portable applications and installers before publishing a release."""
import argparse
import hashlib
from pathlib import Path


def expected_assets(version: str) -> set[str]:
    formats = {
        "Windows": ("-portable.zip", ".msi"),
        "macOS": ("-portable.zip", ".dmg"),
        "Linux": ("-portable.tar.gz", ".deb", ".rpm"),
    }
    assets = {
        f"LetsPlayMC-{version}-{platform}-{arch}-tauri{suffix}"
        for platform, suffixes in formats.items()
        for arch in ("amd64", "arm64")
        for suffix in suffixes
    }
    # makepkg uses the version and pkgrel from packaging/arch/PKGBUILD.tauri.in.
    assets.add(f"letsplaymc-{version.replace('-', '_')}-1-x86_64.pkg.tar.zst")
    return assets


def validate_assets(version: str, directory: Path) -> int:
    expected = expected_assets(version)
    files = {path.name: path for path in directory.iterdir()}
    errors = [f"Missing release asset: {name}" for name in sorted(expected - files.keys())]
    errors.extend(f"Unexpected release asset: {name}" for name in sorted(files.keys() - expected))
    for name in sorted(expected & files.keys()):
        path = files[name]
        if path.is_symlink() or not path.is_file():
            errors.append(f"Release asset is not a regular file: {name}")
        elif path.stat().st_size == 0:
            errors.append(f"Empty release asset: {name}")
    if errors:
        raise ValueError("\n".join(errors))

    checksums = []
    for name in sorted(expected):
        with files[name].open("rb") as asset:
            digest = hashlib.file_digest(asset, "sha256").hexdigest()
        checksums.append(f"{digest}  {name}\n")
    (directory / "SHA256SUMS.txt").write_text("".join(checksums), encoding="ascii", newline="\n")
    return len(checksums)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("version")
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    try:
        count = validate_assets(args.version, args.directory)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Release asset validation failed:\n{error}\n")
    print(f"Validated {count} release assets and wrote SHA256SUMS.txt")


if __name__ == "__main__":
    main()
