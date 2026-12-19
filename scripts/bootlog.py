#!/usr/bin/env python3
"""Classify Cheater OS serial logs without claiming unobserved boot milestones."""
from __future__ import annotations
import argparse
import json
import re
import sys
from pathlib import Path
from typing import Any

MILESTONES: tuple[tuple[str, tuple[str, ...]], ...] = (
    ("loader_handoff", ("[EBS] jumping to kernel",)),
    ("kernel_started", ("Darwin Kernel Version",)),
    ("vm_initialized", ("vm_page_bootstrap", "pmap_startup")),
    ("scheduler_or_ipc_initialized", ("ulock_initialize", "ipc_init", "sched_init")),
    ("iokit_started", ("IOKit", "I/O Kit")),
    ("bsd_init_reached", ("bsd_init",)),
    ("userspace_prompt_reached", ("Cheater Shell", "cheater:/$")),
)
PANIC_RE = re.compile(r"\bpanic\s*\(", re.IGNORECASE)
ACPI_BLOCKER = 'Unable to find driver for this platform: "ACPI"'

def analyze_boot_log(log_text: str) -> dict[str, Any]:
    """Return milestone evidence and the first actionable blocker."""
    lines = log_text.splitlines()
    milestones: dict[str, bool] = {}
    evidence: dict[str, str | None] = {}
    for name, markers in MILESTONES:
        match = next(((n, line.strip()) for n, line in enumerate(lines, 1)
                      if any(m.casefold() in line.casefold() for m in markers)), None)
        milestones[name] = match is not None
        evidence[name] = f"line {match[0]}: {match[1]}" if match else None

    panic_match = next(((n, line.strip()) for n, line in enumerate(lines, 1)
                        if PANIC_RE.search(line)), None)
    acpi_match = next(((n, line.strip()) for n, line in enumerate(lines, 1)
                       if ACPI_BLOCKER.casefold() in line.casefold()), None)

    if milestones["userspace_prompt_reached"]:
        stage = "userspace"
    elif milestones["bsd_init_reached"]:
        stage = "BSD initialization"
    elif milestones["iokit_started"]:
        stage = "I/O Kit"
    elif milestones["vm_initialized"]:
        stage = "VM initialization"
    elif milestones["kernel_started"]:
        stage = "early kernel"
    elif milestones["loader_handoff"]:
        stage = "kernel handoff"
    else:
        stage = "unknown / loader"

    if acpi_match:
        blocker = {"kind": "missing_acpi_platform_expert", "line": acpi_match[0], "message": acpi_match[1]}
    elif panic_match:
        blocker = {"kind": "kernel_panic", "line": panic_match[0], "message": panic_match[1]}
    else:
        blocker = None

    return {
        "stage": stage,
        "reached_userspace": milestones["userspace_prompt_reached"],
        "panic_detected": panic_match is not None,
        "blocker": blocker,
        "milestones": milestones,
        "evidence": evidence,
        "line_count": len(lines),
    }

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, help="QEMU serial log to inspect")
    parser.add_argument("--json", action="store_true", help="emit machine-readable JSON")
    parser.add_argument("--strict", action="store_true",
                        help="return non-zero unless userspace is reached without a panic")
    args = parser.parse_args()
    try:
        report = analyze_boot_log(args.log.read_text(encoding="utf-8", errors="replace"))
    except OSError as exc:
        print(f"error: cannot read {args.log}: {exc}", file=sys.stderr)
        return 2
    if args.json:
        print(json.dumps(report, indent=2))
    else:
        print("Cheater OS boot-log analysis")
        print("============================")
        print(f"Detected stage: {report['stage']}")
        print(f"Userspace prompt: {'yes' if report['reached_userspace'] else 'no'}")
        print(f"Kernel panic: {'yes' if report['panic_detected'] else 'no'}")
        print("\nMilestones:")
        for name, reached in report["milestones"].items():
            detail = report["evidence"][name]
            print(f"  [{'x' if reached else ' '}] {name}" + (f" — {detail}" if detail else ""))
        if report["blocker"]:
            b = report["blocker"]
            print(f"\nBlocker ({b['kind']}, line {b['line']}):\n  {b['message']}")
        print("\nThis report reflects log markers only; it does not replace a boot test.")
    if args.strict and (not report["reached_userspace"] or report["panic_detected"]):
        return 1
    return 0

if __name__ == "__main__":
    sys.exit(main())
