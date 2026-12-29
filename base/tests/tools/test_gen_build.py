import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOL = Path(__file__).resolve().parents[2] / "tools" / "gen_build.py"


def generate(address):
    """The exit code and the header."""
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder) / "ol_build.hpp"
        command = [sys.executable, TOOL, "--commit", "abc", "--update-url", address, "--out", out]
        result = subprocess.run(command, capture_output=True, check=False)
        return result.returncode, out.read_text() if out.exists() else ""


class GenBuild(unittest.TestCase):
    def test_has_the_address(self):
        address = "https://raw.githubusercontent.com/a/b/main/GTA%20VI/menu/VERSION"
        self.assertIn(f'updateUrl[] = "{address}";', generate(address)[1])

    def test_may_have_none(self):
        self.assertIn('updateUrl[] = "";', generate("")[1])

    def test_knows_the_releases_of_the_same_repository(self):
        address = "https://raw.githubusercontent.com/a/b.c/main/GTA%20VI/menu/VERSION"
        self.assertIn('releaseUrl[] = "https://github.com/a/b.c/releases/download/";', generate(address)[1])
        for other in ("", "https://example.com/a/b/VERSION", "https://raw.githubusercontent.com/VERSION"):
            self.assertIn('releaseUrl[] = "";', generate(other)[1])

    def test_refuses_what_is_no_address(self):
        for address in ("http://a/b", 'https://a/"; int x', "https://a/b c", "file:///a"):
            self.assertNotEqual(generate(address)[0], 0)


if __name__ == "__main__":
    unittest.main()
