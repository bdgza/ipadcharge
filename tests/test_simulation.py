import unittest

from simulation.controller import Controller


class ThresholdSimulation(unittest.TestCase):
    def test_boundaries_and_deadband(self):
        c = Controller()
        self.assertEqual(c.interval, 30)
        self.assertEqual([c.poll(p, True, True) for p in [60, 65, 65, 41, 40, 50]],
                         [False, True, True, True, False, False])

    def test_invalid_or_disconnected_releases(self):
        c = Controller(20, 80, 10)
        for sample in [(80, False, True), (80, True, False), (None, True, True),
                       (float('nan'), True, True), (101, True, True)]:
            self.assertTrue(c.poll(80, True, True))
            self.assertFalse(c.poll(*sample))
            self.assertFalse(c.poll(65, True, True))

    def test_invalid_settings(self):
        for config in [(65, 45, 30), (50, 50, 30), (-1, 65, 30), (45, 101, 30), (45, 65, 0)]:
            with self.assertRaises(ValueError):
                Controller(*config)
