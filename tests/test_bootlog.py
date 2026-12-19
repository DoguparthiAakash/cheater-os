import importlib.util
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "scripts" / "bootlog.py"
SPEC = importlib.util.spec_from_file_location("cheater_bootlog", SCRIPT)
bootlog = importlib.util.module_from_spec(SPEC)
assert SPEC and SPEC.loader
SPEC.loader.exec_module(bootlog)


class BootLogTests(unittest.TestCase):
    def test_current_acpi_panic_is_classified(self):
        log = """[EBS] jumping to kernel
Darwin Kernel Version 21.6.0
pmap_startup
vm_page_bootstrap
ulock_initialize>thread_max=2560
panic(cpu 0 caller 0xffffff8000a37b2d): Unable to find driver for this platform: "ACPI". @IOPlatformExpert.cpp:2314
"""
        report = bootlog.analyze_boot_log(log)
        self.assertEqual(report["stage"], "VM initialization")
        self.assertTrue(report["panic_detected"])
        self.assertFalse(report["reached_userspace"])
        self.assertEqual(report["blocker"]["kind"], "missing_acpi_platform_expert")
        self.assertEqual(report["blocker"]["line"], 6)
        self.assertFalse(report["milestones"]["platform_expert_started"])

    def test_platform_root_and_pid1_milestones(self):
        log = """[EBS] jumping to kernel
Darwin Kernel Version 21.6.0
CheaterPlatformExpert: start()
bsd_init
BSD root: md0
cheater-init: PID 1
"""
        report = bootlog.analyze_boot_log(log)
        self.assertEqual(report["stage"], "PID 1")
        self.assertTrue(report["milestones"]["platform_expert_started"])
        self.assertTrue(report["milestones"]["bsd_init_reached"])
        self.assertTrue(report["milestones"]["root_mounted"])
        self.assertTrue(report["milestones"]["pid1_started"])
        self.assertFalse(report["reached_userspace"])

    def test_userspace_prompt_requires_explicit_marker(self):
        report = bootlog.analyze_boot_log(
            "[EBS] jumping to kernel\\nDarwin Kernel Version 21.6.0\\n"
            "bsd_init\\nCheater Shell 0.1.0 - type help\\ncheater:/$"
        )
        self.assertEqual(report["stage"], "userspace")
        self.assertTrue(report["reached_userspace"])
        self.assertFalse(report["panic_detected"])

    def test_empty_log_does_not_claim_progress(self):
        report = bootlog.analyze_boot_log("")
        self.assertEqual(report["stage"], "unknown / loader")
        self.assertFalse(any(report["milestones"].values()))
        self.assertIsNone(report["blocker"])

    def test_generic_panic_is_detected(self):
        report = bootlog.analyze_boot_log("panic(cpu 0): unexpected fault")
        self.assertTrue(report["panic_detected"])
        self.assertEqual(report["blocker"]["kind"], "kernel_panic")


if __name__ == "__main__":
    unittest.main()
