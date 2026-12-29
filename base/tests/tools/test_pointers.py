import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[2] / "tools"
sys.path.insert(0, str(TOOLS))

import pointers  # noqa: E402


class Pointers(unittest.TestCase):
    def test_takes_functions_from_all_over_the_code(self):
        every = {0x5000 - i * 8: 0x100 + i for i in range(101)}
        chosen = pointers.spread(every, 5)
        self.assertEqual(sorted(chosen.values()), [0x100, 0x119, 0x132, 0x14B, 0x164])
        self.assertEqual(list(chosen), sorted(chosen))
        self.assertTrue(all(every[place] == target for place, target in chosen.items()))

    def test_takes_a_function_once(self):
        self.assertEqual(pointers.spread({0x10: 1, 0x20: 1, 0x30: 2}, 2), {0x10: 1, 0x30: 2})

    def test_refuses_a_file_with_too_few(self):
        with self.assertRaises(ValueError):
            pointers.spread({0x10: 1}, 2)


if __name__ == "__main__":
    unittest.main()
