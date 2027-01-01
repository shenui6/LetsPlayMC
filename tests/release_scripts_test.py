import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("prepare_release", Path(__file__).resolve().parent.parent / "scripts/prepare-release.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class ReleaseVersionTests(unittest.TestCase):
    def test_stable_is_exact_version(self):
        self.assertEqual(module.release_metadata("1.2.3", "releases", "42"),
                         {"version": "1.2.3", "tag": "v1.2.3", "prerelease": "false"})

    def test_dev_is_unique_and_is_prerelease(self):
        first = module.release_metadata("0.2.0", "dev", "12")
        self.assertEqual(first, {"version": "0.2.0-dev.12", "tag": "v0.2.0-dev.12", "prerelease": "true"})
        self.assertNotEqual(first["tag"], module.release_metadata("0.2.0", "dev", "13")["tag"])

    def test_invalid_input_cannot_be_used_as_a_tag_or_command(self):
        for version in ["v1.2.3", "1.2", "01.2.3", "1.2.3-dev", "1.2.3\nX=Y", "$(id)", "1.2.3;echo test", " 1.2.3"]:
            with self.subTest(version=version), self.assertRaises(ValueError):
                module.release_metadata(version, "releases", "12")
        for channel, number in [("stable", "12"), ("dev", "0"), ("dev", "1\nX=Y")]:
            with self.assertRaises(ValueError):
                module.release_metadata("1.2.3", channel, number)


class ReleaseAssetsTests(unittest.TestCase):
    asset_suffixes = (
        "Windows-amd64-tauri-portable.zip", "Windows-amd64-tauri.msi",
        "Windows-arm64-tauri-portable.zip", "Windows-arm64-tauri.msi",
        "macOS-amd64-tauri-portable.zip", "macOS-amd64-tauri.dmg",
        "macOS-arm64-tauri-portable.zip", "macOS-arm64-tauri.dmg",
        "Linux-amd64-tauri-portable.tar.gz", "Linux-amd64-tauri.deb", "Linux-amd64-tauri.rpm",
        "Linux-arm64-tauri-portable.tar.gz", "Linux-arm64-tauri.deb", "Linux-arm64-tauri.rpm",
    )

    def make_assets(self, directory, version, arch_package):
        names = [f"LetsPlayMC-{version}-{suffix}" for suffix in self.asset_suffixes] + [arch_package]
        for name in names:
            (directory / name).write_bytes(b"abc")
        return sorted(names)

    def run_validator(self, directory, version):
        validator = Path(__file__).resolve().parent.parent / "scripts/validate-release-assets.py"
        return subprocess.run([sys.executable, str(validator), version, str(directory)],
                              capture_output=True, text=True, check=False)

    def test_checksums_cover_all_fifteen_stable_and_dev_packages(self):
        for version, arch_package in (
            ("26.1.2", "letsplaymc-26.1.2-1-x86_64.pkg.tar.zst"),
            ("26.1.2-dev.42", "letsplaymc-26.1.2_dev.42-1-x86_64.pkg.tar.zst"),
        ):
            with self.subTest(version=version), tempfile.TemporaryDirectory() as tmp:
                directory = Path(tmp)
                names = self.make_assets(directory, version, arch_package)
                result = self.run_validator(directory, version)
                self.assertEqual(result.returncode, 0, result.stderr)
                digest = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
                self.assertEqual((directory / "SHA256SUMS.txt").read_text(encoding="ascii").splitlines(),
                                 [f"{digest}  {name}" for name in names])

    def test_extra_arch_debug_package_blocks_release(self):
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            version = "26.1.2"
            self.make_assets(directory, version, "letsplaymc-26.1.2-1-x86_64.pkg.tar.zst")
            debug_package = "letsplaymc-debug-26.1.2-1-x86_64.pkg.tar.zst"
            (directory / debug_package).write_bytes(b"debug")
            result = self.run_validator(directory, version)
            self.assertEqual(result.returncode, 1)
            self.assertIn(f"Unexpected release asset: {debug_package}", result.stderr)
            self.assertFalse((directory / "SHA256SUMS.txt").exists())

    def test_reports_missing_and_empty_installers(self):
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            version = "26.1.2"
            self.make_assets(directory, version, "letsplaymc-26.1.2-1-x86_64.pkg.tar.zst")
            missing = "LetsPlayMC-26.1.2-Windows-arm64-tauri.msi"
            empty = "LetsPlayMC-26.1.2-Linux-amd64-tauri.rpm"
            (directory / missing).unlink()
            (directory / empty).write_bytes(b"")
            result = self.run_validator(directory, version)
            self.assertEqual(result.returncode, 1)
            self.assertIn(f"Missing release asset: {missing}", result.stderr)
            self.assertIn(f"Empty release asset: {empty}", result.stderr)
            self.assertFalse((directory / "SHA256SUMS.txt").exists())


if __name__ == "__main__":
    unittest.main()
