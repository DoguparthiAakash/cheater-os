#!/usr/bin/env python3
"""Independent replacement for Apple's internal SDK availability.pl.

XNU's build system invokes $SDKROOT/usr/local/libexec/availability.pl to
enumerate platform versions used when generating <sys/_symbol_aliasing.h>.
The public Command Line Tools SDK does not ship this internal helper, so we
provide a compatible, independently written implementation.

This tool only emits version numbers consumed by Apple's own
make_symbol_aliasing.sh; it contains no Apple code.
"""
import sys

MACOSX = [
    "10.0", "10.1", "10.2", "10.3", "10.4", "10.5", "10.6", "10.7",
    "10.8", "10.9", "10.10", "10.11", "10.12", "10.13", "10.14", "10.15",
    "11.0", "12.0", "13.0", "14.0", "15.0", "26.0",
]
IOS = [
    "2.0", "3.0", "4.0", "5.0", "6.0", "7.0", "8.0", "9.0", "10.0",
    "11.0", "12.0", "13.0", "14.0", "15.0", "16.0", "17.0", "18.0", "26.0",
]
WATCHOS = ["1.0", "2.0", "3.0", "4.0", "5.0", "6.0", "7.0", "8.0", "9.0", "10.0", "11.0"]
TVOS = ["9.0", "10.0", "11.0", "12.0", "13.0", "14.0", "15.0", "16.0", "17.0", "18.0"]
DRIVERKIT = ["19.0", "20.0", "21.0", "22.0", "23.0", "24.0", "25.0"]


def emit(versions):
    for v in versions:
        print(v)


def main():
    if len(sys.argv) == 1 or sys.argv[1] in ("-h", "--help"):
        print("usage: availability.pl [--ios|--macosx|--watchos|--tvos|--driverkit|--all]",
              file=sys.stderr)
        return 0 if len(sys.argv) > 1 else 1
    flags = set(sys.argv[1:])
    if "--all" in flags:
        flags = {"--ios", "--macosx", "--watchos", "--tvos", "--driverkit"}
    for flag in ("--ios", "--macosx", "--watchos", "--tvos", "--driverkit"):
        if flag in flags:
            emit({"ios": IOS, "macosx": MACOSX, "watchos": WATCHOS,
                  "tvos": TVOS, "driverkit": DRIVERKIT}[flag[2:]])
    unknown = flags - {"--ios", "--macosx", "--watchos", "--tvos", "--driverkit"}
    if unknown:
        print(f"availability.pl: unknown option {sorted(unknown)[0]}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
