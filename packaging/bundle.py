"""Build an offline, manually installed jailbreak application archive."""
import plistlib
import shutil
import tarfile
from pathlib import Path

root = Path("build")
bundle = root / "distribution"
app = bundle / "iPadCharge.app"
app.mkdir(parents=True, exist_ok=True)
shutil.copy2(root / "gui/iPadCharge", app)
for name in ("ipadcharge", "ipadchargectl", "ipadcharged"):
    shutil.copy2(root / name, bundle)
shutil.copy2("packaging/install.sh", bundle)
shutil.copy2("packaging/ipadcharge-session", bundle)
orientations = ["UIInterfaceOrientation" + suffix for suffix in
                ("Portrait", "PortraitUpsideDown", "LandscapeLeft", "LandscapeRight")]
info = dict(CFBundleIdentifier="local.ipadcharge.panel", CFBundleDisplayName="iPadCharge",
            CFBundleExecutable="iPadCharge", CFBundlePackageType="APPL",
            CFBundleVersion="2", CFBundleShortVersionString="1.1", MinimumOSVersion="10.0",
            UIDeviceFamily=[2], UISupportedInterfaceOrientations=orientations,
            UIRequiresFullScreen=True, LSRequiresIPhoneOS=True)
(app / "Info.plist").write_bytes(plistlib.dumps(info))
service = dict(Label="local.ipadcharge.controller",
               ProgramArguments=["/usr/local/libexec/ipadcharged"], RunAtLoad=False, KeepAlive=False,
               WatchPaths=["/var/mobile/Library/iPadCharge/wake"])
(bundle / "controller.plist").write_bytes(plistlib.dumps(service))
with tarfile.open(root / "iPadCharge-install.tar.gz", "w:gz") as archive:
    archive.add(bundle, arcname="iPadCharge-install")
