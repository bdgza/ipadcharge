"""Host-only threshold simulation. Input rows represent scheduled polls."""

import argparse
import math


class Controller:
    def __init__(self, lower=40, upper=65, interval=30):
        if not 0 <= lower < upper <= 100 or not 1 <= interval <= 120:
            raise ValueError("require 0 <= lower < upper <= 100 and interval 1..120")
        self.lower = lower
        self.upper = upper
        self.interval = interval
        self.inhibit = False

    def poll(self, percent, connected, fresh):
        if not connected or not fresh or percent is None or not 0 <= percent <= 100:
            self.inhibit = False
        elif percent >= self.upper:
            self.inhibit = True
        elif percent <= self.lower:
            self.inhibit = False
        return self.inhibit


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lower", type=float, default=40)
    parser.add_argument("--upper", type=float, default=65)
    parser.add_argument("--interval", type=int, default=30)
    parser.add_argument("percent", type=float, nargs="+", help="successive fresh, connected samples")
    args = parser.parse_args()
    try:
        controller = Controller(args.lower, args.upper, args.interval)
    except ValueError as error:
        parser.error(str(error))
    for index, percent in enumerate(args.percent):
        inhibit = controller.poll(percent, connected=True, fresh=math.isfinite(percent))
        print(index * controller.interval, percent, "inhibit" if inhibit else "allow")
