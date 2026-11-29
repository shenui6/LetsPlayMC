import importlib.util
from pathlib import Path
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


if __name__ == "__main__":
    unittest.main()
