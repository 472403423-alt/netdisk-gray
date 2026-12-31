# 贡献和测试

## 反馈问题

请说明系统、客户端版本、屏幕数量、缩放比例、窗口大小和操作顺序。用空白测试目录复现即可。请遮掉文件名、头像、账号、分享链接及路径。若问题可能涉及敏感信息，请勿在公开 Issue 提交凭据、私人数据或完整日志。

## 修改代码

- Mac 窗口识别与遮挡计算在 `macos/app/Geometry.swift`，绘制与菜单在 `macos/app/main.swift`，进程联动在 `macos/launcher/Launcher.swift`。
- Windows 筛选规则和生命周期判断在 `windows/policy.h`，窗口、托盘和联动逻辑在 `windows/NetdiskGray.c`。资源由 `windows/resources.py` 生成。
- 修改窗口识别或退出逻辑时，请先加一条可复现问题的测试，再修改实现。提交时附上测试结果和仍需验证的平台。构建产物、个人配置和客户端安装包请留在仓库外。

## 自动化测试

在仓库根目录运行。macOS 构建会运行窗口几何、导航和进程联动测试，并核验本机签名。登录配置测试使用临时目录和模拟系统命令，不改动登录项。

```sh
bash macos/build.sh
python3 -B macos/test_login.py
```

已登录图形桌面的 Mac 可另行运行下列联动测试。它只启动两个临时模拟 App 和测试助手，覆盖隐藏、连续重开、手动退出与恢复。请勿同时运行两份测试。

```sh
python3 -IB macos/launcher/integration.py
```

Windows 构建步骤见 [README](README.md)。`windows/build.py` 会编译运行 `tests.c`，再检查输出文件的架构、GUI 子系统、应用清单与版本资源。在 Mac 上安装 Zig 0.13.0 后，也可以执行 `python3 windows/build.py` 交叉编译。Windows x64 专用的依赖文件不适用于 Mac。

GitHub Actions 在推送、拉取请求和手动触发时构建两端并运行非交互测试。工作流只读检出代码，不上传应用，不创建 Release。工作流固定了 [checkout 的提交](https://github.com/actions/checkout/commit/de0fac2e4500dabe0009e67214ff5f5447ce83dd) 和 [Windows 编译器包的校验值](https://pypi.org/project/ziglang/0.13.0/#files)。

## 发布前的实机检查

在 Windows 上，先按 README 的步骤构建，再运行网盘和灰层。需要进一步诊断时，可以在仓库根目录用 PowerShell 编译并运行可选工具。启动检查后有 5 秒时间将网盘首页置于前台，请保持窗口无遮挡。

```powershell
python -m ziglang cc -target x86_64-windows-gnu -Os windows/verify_live.c -o build/windows/VerifyLive.exe -lcomctl32 -ldwmapi -lole32 -luuid -lshell32 -ladvapi32 -luser32 -lgdi32
.\build\windows\VerifyLive.exe
```

若使用独立安装的 Zig，把 `python -m ziglang` 换成 `zig`。工具会检查当前窗口的层级、灰度和 20 个位置的鼠标命中情况，并在测试进程中模拟最小化和恢复。它不发送点击。命令行末尾可加仍在运行的网盘启动进程 PID，测试能否切换到另一个进程中的首页。输出包含进程号、窗口尺寸和缩放信息。

1. 关闭网盘并启用联动。确认网盘没有被主动打开，随后打开网盘并检查灰层位置。
2. 逐档调整亮度，右键暂停和恢复，检查点击、滚动、拖动及重命名操作。
3. 反复进入文件夹并前进、后退，切换其他应用，检查闪白、层级及遮挡。
4. 测试最小化、还原、跨屏和独立播放器。记录系统、版本、显示缩放和复现情况。
5. 手动退出灰层，确认同一网盘进程中不会反复拉起。彻底退出并重开网盘，确认恢复联动。
6. 在 Windows 上测试刚启动就停止、暂停时停止和重新登录。确认退出联动后没有灰层残留。
7. 在 Mac 上验证全新安装、取消登录项和旧配置保护。确认取消后重新登录不会再启动助手。
8. 公开前复核许可证、署名、仓库可见性与提交邮箱，确认源码包不含构建产物和本地资料。对外提供二进制前单独核验签名与发行包。
