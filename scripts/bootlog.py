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
    ("platform_expert_started", ("CheaterPlatformExpert: start()",)),
    ("bsd_init_reached", ("bsd_init",)),
    ("root_mounted", ("BSD root: md0", "root on md0", "mockfs: mounted")),
    ("pid1_started", ("cheater-init: PID",)),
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
        match = next(
            ((n, line.strip()) for n, line in enumerate(lines, 1)
             if any(marker.casefold() in line.casefold() for marker in markers)),
            None,
        )
        milestones[name] = match is not None
        evidence[name] = f"line {match[0]}: {match[1]}" if match else None

    panic_match = next(
        ((n, line.strip()) for n, line in enumerate(lines, 1) if PANIC_RE.search(line)),
        None,
    )
    acpi_match = next(
        ((n, line.strip()) for n, line in enumerate(lines, 1)
         if ACPI_BLOCKER.casefold() in line.casefold()),
        None,
    )

    ordered_stages = (
        ("userspace_prompt_reached", "userspace"),
        ("pid1_started", "PID 1"),
        ("root_mounted", "root filesystem"),
        ("bsd_init_reached", "BSD initialization"),
        ("platform_expert_started", "platform expert"),
        ("iokit_started", "I/O Kit"),
        ("vm_initialized", "VM initialization"),
        ("kernel_started", "early kernel"),
        ("loader_handoff", "kernel handoff"),
    )
    stage = next((label for key, label in ordered_stages if milestones[key]), "unknown / loader")

    if acpi_match:
        blocker = {
            "kind": "missing_acpi_platform_expert",
            "line": acpi_match[0],
            "message": acpi_match[1],
        }
    elif panic_match:
        blocker = {
            "kind": "kernel_panic",
            "line": panic_match[0],
            "message": panic_match[1],
        }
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
    parser.add_argument(
        "--strict", action="store_true",
        help="return non-zero unless userspace is reached without a panic",
    )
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
            blocker = report["blocker"]
            print(f"\nBlocker ({blocker['kind']}, line {blocker['line']}):")
            print(f"  {blocker['message']}")
        print("\nThis report reflects log markers only; it does not replace a boot test.")

    if args.strict and (not report["reached_userspace"] or report["panic_detected"]):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
