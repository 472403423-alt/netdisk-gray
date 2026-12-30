import AppKit

// 仅打包为临时的模拟应用。所有标记都放在模拟应用旁边。
private final class Fixture: NSObject, NSApplicationDelegate {
    private let directory = Bundle.main.bundleURL.deletingLastPathComponent()
    private let id: String
    private var timer: Timer?
    private var ownsPID = false

    init(id: String) {
        self.id = id
        super.init()
    }

    private func marker(_ suffix: String) -> URL {
        directory.appendingPathComponent(id + "." + suffix)
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        do {
            let pid = String(ProcessInfo.processInfo.processIdentifier)
            try Data(pid.utf8).write(to: marker("pid"), options: .withoutOverwriting)
            ownsPID = true
        } catch {
            NSApp.terminate(nil)
            return
        }
        timer = Timer.scheduledTimer(timeInterval: 0.1, target: self,
                                     selector: #selector(poll), userInfo: nil, repeats: true)
        DispatchQueue.main.asyncAfter(deadline: .now() + 90) { NSApp.terminate(nil) }
    }

    @objc private func poll() {
        let files = FileManager.default
        if files.fileExists(atPath: marker("quit").path) {
            try? files.removeItem(at: marker("quit"))
            NSApp.terminate(nil)
            return
        }
        if files.fileExists(atPath: marker("hide").path) {
            NSApp.hide(nil)
            try? files.removeItem(at: marker("hide"))
        }
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        false
    }

    func applicationWillTerminate(_ notification: Notification) {
        timer?.invalidate()
        if ownsPID { try? FileManager.default.removeItem(at: marker("pid")) }
    }
}

guard let id = Bundle.main.bundleIdentifier,
      ["studio.4t.test.gray.mock", "studio.4t.test.disk.mock"].contains(id) else {
    exit(64)
}
let app = NSApplication.shared
app.setActivationPolicy(.accessory)
private let fixture = Fixture(id: id)
app.delegate = fixture
withExtendedLifetime(fixture) { app.run() }
