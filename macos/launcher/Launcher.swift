import AppKit
import OSLog

// 仅按百度网盘主进程的生命周期联动。手动退出灰底后，同一进程不再触发。
struct LaunchGate {
    #if INTEGRATION
    static let netdisk = "studio.4t.test.disk.mock"
    static let gray = "studio.4t.test.gray.mock"
    #else
    static let netdisk = "com.baidu.netdisk"
    static let gray = "studio.4t.netdisk-neutral-gray"
    #endif
    private(set) var seen: Set<pid_t> = []
    var hasDisk: Bool { !seen.isEmpty }

    mutating func started(_ id: String?, _ pid: pid_t, grayRunning: Bool) -> Bool {
        guard id == Self.netdisk, pid > 0, seen.insert(pid).inserted else { return false }
        return !grayRunning
    }

    // 只有最后一个网盘主进程真正退出时才安排关闭。终止通知可能已没有包标识。
    @discardableResult
    mutating func ended(_ id: String?, _ pid: pid_t) -> Bool {
        guard id == Self.netdisk || id == nil, seen.remove(pid) != nil else { return false }
        return seen.isEmpty
    }
}

#if !TESTING
private final class Launcher: NSObject {
    private let workspace = NSWorkspace.shared
    private let log = Logger(subsystem: "studio.4t.netdisk-gray-launch", category: "launch")
    #if INTEGRATION
    private let grayURL = URL(fileURLWithPath: CommandLine.arguments[0])
        .deletingLastPathComponent().appendingPathComponent("GrayFixture.app", isDirectory: true)
    #else
    private let grayURL = FileManager.default.homeDirectoryForCurrentUser
        .appendingPathComponent("Applications/网盘中性灰.app", isDirectory: true)
    #endif
    private var gate = LaunchGate()
    private var observation: NSKeyValueObservation?
    private var opening = false
    private var closing: NSRunningApplication?
    private var grays: [NSRunningApplication] {
        NSRunningApplication.runningApplications(withBundleIdentifier: LaunchGate.gray).filter {
            !$0.isTerminated && $0.bundleURL?.resolvingSymlinksInPath().path == grayURL.resolvingSymlinksInPath().path
        }
    }

    func start() {
        // 观察系统应用列表的变动，兼容不一定发出普通启动/退出通知的菜单栏程序。
        // 仅查询网盘的实例，不定时轮询，不监听窗口和焦点。
        observation = workspace.observe(\.runningApplications, options: [.initial]) { [weak self] _, _ in
            DispatchQueue.main.async { self?.syncDiskProcesses() }
        }
    }

    private var disks: [NSRunningApplication] {
        NSRunningApplication.runningApplications(withBundleIdentifier: LaunchGate.netdisk)
            .filter { !$0.isTerminated && $0.processIdentifier > 0 }
    }

    private func syncDiskProcesses() {
        let current = disks
        let pids = Set(current.map { $0.processIdentifier })
        guard pids != gate.seen else { return }
        #if INTEGRATION
        print("模拟网盘进程变化", gate.seen, "->", pids)
        #endif
        // 先登记新的进程，避免一次更新中恰好出现网盘重启而先撤销灰底。
        for app in current where !gate.seen.contains(app.processIdentifier) {
            if gate.started(app.bundleIdentifier, app.processIdentifier, grayRunning: opening || !grays.isEmpty) {
                openGray()
            }
        }
        for pid in gate.seen.subtracting(pids) {
            if gate.ended(LaunchGate.netdisk, pid) { scheduleClose() }
        }
    }

    // 网盘升级、快速重启时不让灰底闪退。窗口关闭、最小化、隐藏都不会走到这里。
    private func scheduleClose() {
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.45) { [weak self] in
            guard let self = self, !self.gate.hasDisk, !self.opening, self.closing == nil else { return }
            guard self.disks.isEmpty, let gray = self.grays.first else { return }
            guard gray.terminate() else {
                self.log.error("网盘中性灰未接受正常退出请求")
                return
            }
            self.closing = gray
            self.finishClose(gray, attempts: 20)
        }
    }

    // 仅在本程序已发出退出请求时短暂复核，处理网盘恰好在灰底退出过程中重开的情况。
    private func finishClose(_ gray: NSRunningApplication, attempts: Int) {
        if gray.isTerminated {
            closing = nil
            log.notice("网盘已退出，中性灰已关闭")
            if gate.hasDisk && !opening && grays.isEmpty { openGray() }
        } else if attempts > 0 {
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.15) { [weak self] in
                self?.finishClose(gray, attempts: attempts - 1)
            }
        } else {
            closing = nil
            log.error("网盘中性灰仍在运行，未强制终止")
        }
    }

    private func openGray() {
        guard Bundle(url: grayURL)?.bundleIdentifier == LaunchGate.gray else {
            log.error("未在用户的应用程序文件夹找到网盘中性灰")
            return
        }
        let config = NSWorkspace.OpenConfiguration()
        config.activates = false
        config.createsNewApplicationInstance = false
        config.addsToRecentItems = false
        opening = true
        workspace.openApplication(at: grayURL, configuration: config) { [weak self] result, error in
            DispatchQueue.main.async {
                guard let self = self else { return }
                self.opening = false
                if let error = error {
                    self.log.error("启动灰底失败，错误码 \((error as NSError).code, privacy: .public)")
                } else if result?.bundleIdentifier == LaunchGate.gray {
                    self.log.notice("已随百度网盘启动网盘中性灰")
                    if !self.gate.hasDisk { self.scheduleClose() }
                }
            }
        }
    }
}

@main
struct Main {
    static func main() {
        #if INTEGRATION
        setbuf(stdout, nil)
        #endif
        let launcher = Launcher()
        launcher.start()
        withExtendedLifetime(launcher) {
            RunLoop.main.add(Port(), forMode: .default)
            RunLoop.main.run()
        }
    }
}
#endif
