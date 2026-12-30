"""Exercise login configuration inside a temporary home without calling launchctl."""
import plistlib
import subprocess
import tempfile
from pathlib import Path
import unittest
from unittest.mock import Mock
from login import LABEL, configure


class LoginTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.home = Path(tmp.name)
        self.plist = self.home / "Library" / "LaunchAgents" / (LABEL + ".plist")
        self.helper = self.home / "Applications/网盘中性灰.app/Contents/Helpers/NetdiskGrayLauncher"
        self.helper.parent.mkdir(parents=True)
        self.helper.touch(mode=0o755)
        self.run = Mock(return_value=subprocess.CompletedProcess([], 0))

    def test_cycle(self):
        configure("enable", self.home, self.run)
        self.assertEqual(self.run.call_args.args[0][1], "bootstrap")
        self.assertEqual(plistlib.loads(self.plist.read_bytes())["ProgramArguments"], [str(self.helper)])
        configure("enable", self.home, self.run)
        self.assertEqual(self.run.call_count, 3)
        configure("disable", self.home, self.run)
        self.assertEqual(self.run.call_args.args[0][1], "bootout")
        self.assertFalse(self.plist.exists())

    def test_existing_file(self):
        self.plist.parent.mkdir(parents=True)
        self.plist.write_bytes(b"old installation")
        for action in ("enable", "disable"):
            with self.assertRaises(SystemExit):
                configure(action, self.home, self.run)
        self.run.assert_not_called()
        self.assertEqual(self.plist.read_bytes(), b"old installation")

    def test_failed_stop(self):
        configure("enable", self.home, self.run)
        self.run.return_value = subprocess.CompletedProcess([], 1, stderr="Permission denied")
        with self.assertRaises(SystemExit):
            configure("disable", self.home, self.run)
        self.assertTrue(self.plist.exists())
        self.run.return_value = subprocess.CompletedProcess([], 113, stderr="Could not find service")
        configure("disable", self.home, self.run)
        self.assertFalse(self.plist.exists())

    def test_failed_start(self):
        self.run.side_effect = [None, subprocess.CalledProcessError(1, "bootstrap")]
        with self.assertRaises(subprocess.CalledProcessError):
            configure("enable", self.home, self.run)
        self.assertFalse(self.plist.exists())


if __name__ == "__main__":
    unittest.main()
