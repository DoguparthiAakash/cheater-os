Boot-log diagnostics
====================

scripts/bootlog.py reads a saved QEMU serial log and reports only milestones whose explicit markers are present. It is a diagnostic aid, not a substitute for booting the image.

Examples:

    python3 scripts/bootlog.py build/logs/qemu-boot4.log
    python3 scripts/bootlog.py build/logs/qemu-boot4.log --json
    python3 scripts/bootlog.py build/logs/qemu-serial.log --strict

The current known ACPI platform-expert panic is identified separately from a generic kernel panic. A strict run exits non-zero until a userspace prompt is observed and no panic marker is present. The analyzer never upgrades a stage based on an expected boot sequence.
