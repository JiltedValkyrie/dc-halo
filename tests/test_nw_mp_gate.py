"""BuildGate for MP_CHUPATHINGY (mk/mp.mk): 0 and 1 build; yes, "0 1", 2 and an empty value stop make (dry run, nothing compiled).

The gate lost its test in the lamb2k PR (#220 review, issue #240, test gap): the old check accepted "0 1" and an empty value."""
import unittest

from tests.test_mp_makefile import MAKE, dry


@unittest.skipUnless(MAKE, "GNU make unavailable")
class MpChupathingyGate(unittest.TestCase):
    def test_zero_and_one_build(self):
        dry("mp-elf", None, "MP_CHUPATHINGY=0")
        dry("mp-elf", None, "MP_CHUPATHINGY=1")

    def test_other_values_stop_make(self):
        for value in ("yes", "0 1", "2", ""):
            with self.subTest(value=value), self.assertRaises(AssertionError) as cm:
                dry("mp-elf", None, "MP_CHUPATHINGY=" + value)
            self.assertIn("MP_CHUPATHINGY must be 0 or 1", str(cm.exception))


if __name__ == "__main__":
    unittest.main()
