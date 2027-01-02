"""Both Windows update checks must cover the programs in a staged campaign."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]


class CampaignUpdate(unittest.TestCase):
    def test_running_programs(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            build = root / "build"
            (build / "campaign").mkdir(parents=True)
            for name in ("campaign_client.exe", "campaign/campaign.exe", "libcampaign_vm.dll"):
                (build / name).write_bytes(b"fixture")
            package = root / "launcher/Campaign"
            subprocess.run([sys.executable, "-B", ROOT / "tools/campaign/stage.py", "--platform", "windows",
                            "--build", build, "--output", package], check=True)
            programs = sorted(path.relative_to(root) for path in package.rglob("*.exe"))

        self.assertEqual(len(programs), 2)
        source = ROOT / "dotnet/CoD2Unbound.Windows/Platform/WindowsEngineInventory.cs"
        inventory = source.read_text().split("bool CampaignRunning()", 1)[1].split("\n    }", 1)[0]
        setup = (ROOT / "tools/windows/package/unbound.iss").read_text()
        clients = setup.split("function InstalledClientsBusy(", 1)[1].split("\nend;", 1)[0]
        for program in programs:
            with self.subTest(program=program, guard="launcher"):
                self.assertIn(f'"{program.as_posix()}"', inventory)
            with self.subTest(program=program, guard="Setup"):
                path = program.as_posix().replace("/", "\\")
                self.assertIn(f"Busy(Root + '\\{path}')", clients)
