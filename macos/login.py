"""Opt in or out of per-user launchd integration for the installed app."""
import argparse
import os
from pathlib import Path
import plistlib
import subprocess

LABEL = "studio.4t.netdisk-gray-launch"


def configure(action, home, run=subprocess.run):
    app = home / "Applications" / "网盘中性灰.app"
    helper = app / "Contents" / "Helpers" / "NetdiskGrayLauncher"
    plist = home / "Library" / "LaunchAgents" / (LABEL + ".plist")
    domain = f"gui/{os.getuid()}"
    expected = plistlib.dumps(dict(Label=LABEL, ProgramArguments=[str(helper)],
                                   RunAtLoad=True, LimitLoadToSessionType="Aqua",
                                   ProcessType="Background"))

    if plist.is_symlink() or (plist.exists() and
                              (not plist.is_file() or plist.read_bytes() != expected)):
        raise SystemExit(f"已存在其他联动配置，已保留原文件。请先检查 {plist}")
    if action == "enable":
        if (app.is_symlink() or not helper.is_file() or helper.is_symlink()
                or not os.access(helper, os.X_OK)):
            raise SystemExit(f"请先将本版 App 完整复制到 {app}")
        run(["/usr/bin/codesign", "--verify", "--deep", "--strict", str(app)], check=True)
        if plist.exists():
            print("联动配置已存在。重新登录后会自动生效。")
            return
        plist.parent.mkdir(parents=True, exist_ok=True)
        with plist.open("xb") as f:
            f.write(expected)
        try:
            run(["/bin/launchctl", "bootstrap", domain, str(plist)], check=True)
        except (OSError, subprocess.CalledProcessError):
            if not plist.is_symlink() and plist.read_bytes() == expected:
                plist.unlink()
            raise
        print("已开启当前用户的登录联动。")
    elif action == "disable":
        if not plist.exists():
            print("未找到本版登录配置。")
            return
        result = run(["/bin/launchctl", "bootout", domain, str(plist)], check=False)
        if result.returncode:
            # Do not discard a login item if the service state is uncertain.
            status = run(["/bin/launchctl", "print", domain + "/" + LABEL],
                         capture_output=True, text=True, check=False)
            if not status.returncode or "Could not find service" not in status.stderr:
                raise SystemExit("无法确认联动已停止，已保留配置。请在当前用户的图形会话中重试。")
        if plist.is_symlink() or plist.read_bytes() != expected:
            raise SystemExit("配置已变化，已保留文件。")
        plist.unlink()
        print("已取消登录联动。若菜单栏仍显示「灰」，请从菜单退出。")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["enable", "disable"])
    configure(parser.parse_args().action, Path.home())
