"""仅在临时目录中用两个无界面的模拟应用测试联动。"""
import plistlib
import shutil
import subprocess
import tempfile
import time
from pathlib import Path

source = Path(__file__).resolve().parent
disk = "studio.4t.test.disk.mock"
gray = "studio.4t.test.gray.mock"


def wait_for(test, message):
    for _ in range(100):
        if test():
            return
        time.sleep(0.08)
    raise RuntimeError(message)


def pack(root, name, identifier):
    app = root / (name + ".app")
    exe = app / "Contents" / "MacOS" / name
    exe.parent.mkdir(parents=True)
    shutil.copy2(root / "Fixture", exe)
    (app / "Contents" / "Info.plist").write_bytes(plistlib.dumps(dict(
        CFBundleIdentifier=identifier, CFBundleName=name, CFBundleExecutable=name,
        CFBundlePackageType="APPL", CFBundleVersion="1", LSUIElement=True)))
    subprocess.run(["/usr/bin/codesign", "-s", "-", "--force", str(app)], check=True)
    return app


def run(root):
    opts = ["/usr/bin/swiftc", "-swift-version", "5", "-module-cache-path",
            str(root / "modules")]
    subprocess.run(opts + [str(source / "Fixture.swift"), "-o", str(root / "Fixture")], check=True)
    helper = root / "TestLink"
    subprocess.run(opts + ["-parse-as-library", "-D", "INTEGRATION", "-O",
                           str(source / "Launcher.swift"), "-o", str(helper)], check=True)
    test_disk = pack(root, "DiskFixture", disk)
    pack(root, "GrayFixture", gray)
    disk_pid = root / (disk + ".pid")
    gray_pid = root / (gray + ".pid")

    def start_disk():
        subprocess.run(["/usr/bin/open", "-g", str(test_disk)], check=True)
        wait_for(disk_pid.exists, "模拟网盘未启动")

    def quit_app(identifier):
        (root / (identifier + ".quit")).touch()
        wait_for(lambda: not (root / (identifier + ".pid")).exists(), "模拟应用未退出 " + identifier)

    link = subprocess.Popen([str(helper)])
    try:
        time.sleep(0.6)
        assert link.poll() is None and not gray_pid.exists()
        start_disk()
        wait_for(gray_pid.exists, "模拟网盘未带起灰底")
        first = gray_pid.read_text()
        hide = root / (disk + ".hide")
        hide.touch()
        wait_for(lambda: not hide.exists(), "模拟网盘未处理隐藏标记")
        time.sleep(0.8)
        assert first == gray_pid.read_text()
        print("通过：等待网盘、启动灰底、隐藏网盘保持原进程")
        quit_app(disk)
        wait_for(lambda: not gray_pid.exists(), "模拟网盘退出后灰底未关闭")
        print("通过：网盘退出时灰底正常退出")
        start_disk()
        wait_for(gray_pid.exists, "第二次打开未触发联动")
        quit_app(gray)
        time.sleep(1.0)
        assert not gray_pid.exists() and disk_pid.exists()
        print("通过：网盘重开后联动，单独手动退出灰底后保持关闭")
        quit_app(disk)
        time.sleep(0.7)
        start_disk()
        wait_for(gray_pid.exists, "手动退出后下次启动未恢复")
        quit_app(disk)
        wait_for(lambda: not gray_pid.exists(), "最后一次联动退出失败")
        assert link.poll() is None
        print("通过：再次启动、再次关闭，仅监听器待命")
    finally:
        if link.poll() is None:
            link.terminate()
            link.wait(timeout=4)
        for ident in [disk, gray]:
            if (root / (ident + ".pid")).exists():
                quit_app(ident)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="GrayLinkTest.") as temp:
        run(Path(temp))
