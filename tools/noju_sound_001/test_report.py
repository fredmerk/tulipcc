"""Synthetic parser tests only. No measurements from a device."""
import unittest

from report import trial


LOG = """Play exit reason=hold-stop ui=0 panel=0 touch=0 audio=0 recovery=0 hold=1
Play MIDI messages=12 overflows=0 errors=0 disconnects=0
Sound gesture steps=200
Sound A complete=1 notes=6 window_us=10000000 cpu0=1 cpu1=2 internal=3 psram=4 period_us=5804
Sound block n=1723 sum_us=6000 max_us=5900 late=1
Sound core0 n=1723 sum_us=4000 max_us=3900 late=0
Sound core1 n=1723 sum_us=3000 max_us=2900 late=0
Play end audio=1 usb=1 first_fault=0 trs=1
Play platform shutdown result=0"""


class Capture(unittest.TestCase):
    def test_parse(self):
        info, block, midi = trial(LOG, "A")
        self.assertEqual((info["cpu1"], block["late"], midi["messages"]), (2, 1, 12))

    def test_reject(self):
        for bad in (LOG + "\n" + LOG, LOG.replace("complete=1", "complete=0"),
                    LOG.replace("steps=200", "steps=199"), LOG.replace("messages=12", "messages=1"),
                    LOG.replace("sum_us=6000", "sum_us=lu"), LOG.replace("late=1", "late=20393"),
                    LOG.replace("window_us=10000000", "window_us=171961"),
                    LOG.replace("core1 n=1723", "core1 n=1722"), LOG.replace("hold=1", "hold=0"),
                    LOG.replace("notes=6", "notes=5"), LOG.replace("Sound A ", "Sound FAST24 ")):
            with self.assertRaises(ValueError):
                trial(bad, "A")


if __name__ == "__main__":
    unittest.main()
