import base64
import hashlib
import re
import unittest
from pathlib import Path

HEADER = Path(__file__).parents[2] / "loader/include/ol_loader/authorities.hpp"
ENTRY = re.compile(
    r"/\* (?P<subject>.+)\n\s+\* SHA-256 (?P<sum>[0-9a-f]{64})\n\s+\* until (?P<end>\d{4}-\d\d-\d\d) \*/\n"
    r'\s+"-----BEGIN CERTIFICATE-----\\n"\n(?P<body>(?:\s+"[A-Za-z0-9+/=]+\\n"\n)+)\s+"-----END CERTIFICATE-----\\n",\n'
)


def last_day(data: bytes) -> str:
    """The end is the second of the two dates of a certificate."""
    dates = re.findall(rb"\x17\x0d(\d{12})Z|\x18\x0f(\d{14})Z", data)
    text = (b"20" + dates[1][0] if dates[1][0] else dates[1][1]).decode()
    return f"{text[:4]}-{text[4:6]}-{text[6:8]}"


class Authorities(unittest.TestCase):
    def test_are_what_their_comments_say(self) -> None:
        text = HEADER.read_text()
        entries = list(ENTRY.finditer(text))
        self.assertEqual(len(entries), text.count('"-----BEGIN'))
        self.assertGreaterEqual(len(entries), 14)
        self.assertEqual(len({entry["sum"] for entry in entries}), len(entries))
        for entry in entries:
            with self.subTest(entry["subject"]):
                data = base64.b64decode("".join(re.findall(r'"(.+)\\n"', entry["body"])), validate=True)
                self.assertEqual(hashlib.sha256(data).hexdigest(), entry["sum"])
                self.assertEqual(last_day(data), entry["end"])
                self.assertGreater(entry["end"], "2035")

    def test_have_none_first_that_github_needs(self) -> None:
        """The console did not take the first one of the list."""
        first = ENTRY.search(HEADER.read_text())
        assert first is not None
        self.assertIn("GlobalSign", first["subject"])
        self.assertIn("CN=Root YR", HEADER.read_text())
        self.assertIn("CN=Root YE", HEADER.read_text())


if __name__ == "__main__":
    unittest.main()
