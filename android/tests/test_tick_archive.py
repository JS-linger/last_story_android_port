"""Verify exports from the two isolated timing trials and the live game lock."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest


class TickArchiveTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("javac") and shutil.which("java"), "JDK needed for export checks")
    def test_trial_zip(self):
        root = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as temp:
            subprocess.run(["javac", "-encoding", "UTF-8", "-d", temp, root / "java/TickArchive.java",
                            root / "tests/TickArchiveTest.java"], check=True)
            command = ["java", "-cp", temp, "org.laststory.nativeport.TickArchiveTest", temp]
            subprocess.run(command, check=True)
            if os.name == "posix":
                import fcntl
                with (Path(temp) / "trace06/ticks.csv").open("r+b") as ticks:
                    fcntl.lockf(ticks, fcntl.LOCK_EX | fcntl.LOCK_NB)
                    subprocess.run(command + ["busy"], check=True, timeout=10)
