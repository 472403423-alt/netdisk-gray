import AppKit
import CoreGraphics
import OSLog
import QuartzCore

private let netdiskID = "com.baidu.netdisk"

private final class Shade: NSPanel {
    private let ink = CAShapeLayer()
    private var drawn = [CGRect]()
    func cover(_ parts: [CGRect]) {
        guard drawn != parts || ink.frame.size != frame.size else {return}
        drawn = parts
        let path = CGMutablePath()
        path.addRects(parts)
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        ink.frame = CGRect(origin:.zero, size:frame.size)
        ink.path = path
        CATransaction.commit()
    }
    var painted: Bool { ink.path?.isEmpty == false && ink.superlayer != nil && ink.frame.size == frame.size }
    override var canBecomeKey: Bool { false }
    override var canBecomeMain: Bool { false }
    init() {
        super.init(contentRect: .zero, styleMask: [.borderless, .nonactivatingPanel],
                   backing: .buffered, defer: false)
        isOpaque = false
        backgroundColor = .clear
        isFloatingPanel = false
        level = NSWindow.Level(rawValue:Position.overlayLevel)
        hasShadow = false
        hidesOnDeactivate = false
        isReleasedWhenClosed = false
        isRestorable = false
        isExcludedFromWindowsMenu = true
        ignoresMouseEvents = true
        isMovable = false
        animationBehavior = .none
        collectionBehavior = [.ignoresCycle, .transient, .fullScreenAuxiliary, .moveToActiveSpace]
        if #available(macOS 14, *) {collectionBehavior.insert(.canJoinAllApplications)}
        let fill = NSView()
        fill.wantsLayer = true
        fill.layer?.cornerCurve = .continuous
        fill.layer?.masksToBounds = true
        ink.fillColor = NSColor.black.cgColor
        fill.layer?.addSublayer(ink)
        fill.setAccessibilityElement(false)
        contentView = fill
        title = "百度网盘 · 中性灰"
    }
    override func constrainFrameRect(_ frameRect: NSRect, to screen: NSScreen?) -> NSRect {frameRect}
}

private final class GrayApp: NSObject, NSApplicationDelegate {
    private let defaults = UserDefaults.standard
    private var status: NSStatusItem!
    private var shade: Shade!
    private var targetID: CGWindowID?
    private var owner: NSRunningApplication?
    private var timer: Timer?
    private var lastBox = CGRect.zero
    private var trackingUntil: TimeInterval = 0
    private var lastOrder: TimeInterval = -1
    private var lastFrameUpdate: TimeInterval = -1
    private var previousTarget: Entry?
    private var checks = 0
    private var lifts = 0
    private var gaps = 0
    private var lastProfile = ""
    private var monitoring = false
    private var enabled = true
    private var value = 160
    private var info = ""
    private var lastStatus = ""
    private let log = Logger(subsystem:"studio.4t.netdisk-neutral-gray", category:"state")
    private func report(_ description: String) {
        info = description
        details.title = description
        let state = description + " · " + tintDescription
        guard state != lastStatus else { return }
        lastStatus = state
        // Only report our own status. No window titles, file names or screen contents.
        log.debug("\(state, privacy: .private)")
    }
    private var itemMenu = NSMenu()
    private var details = NSMenuItem()
    private var changes: [NSObjectProtocol] = []
    private let levels = [(192, "浅灰"), (160, "中性灰"), (128, "深灰")]
    private var tintDescription: String {
        levels.first(where: {$0.0 == value})?.1 ?? "中性灰"
    }
    private var live: Bool {owner?.isActive == true}
    private var now: TimeInterval { ProcessInfo.processInfo.systemUptime }

    func applicationDidFinishLaunching(_ notification: Notification) {
        let existing = NSRunningApplication.runningApplications(withBundleIdentifier: Bundle.main.bundleIdentifier ?? "")
        if existing.contains(where: {$0.processIdentifier != ProcessInfo.processInfo.processIdentifier && !$0.isTerminated}) {
            NSApp.terminate(nil); return
        }
        if levels.contains(where: {$0.0 == defaults.integer(forKey: "Brightness")}) {
            value = defaults.integer(forKey: "Brightness")
        }
        shade = Shade()
        status = NSStatusBar.system.statusItem(withLength: NSStatusItem.variableLength)
        if let button = status.button {
            button.imagePosition = .imageLeading
            button.target = self
            button.action = #selector(tapped)
            button.sendAction(on: [.leftMouseUp, .rightMouseUp])
            button.setAccessibilityLabel("网盘中性灰")
        }
        configure()
        let center = NSWorkspace.shared.notificationCenter
        for name in [NSWorkspace.didActivateApplicationNotification, NSWorkspace.didDeactivateApplicationNotification,
                     NSWorkspace.didLaunchApplicationNotification,
                     NSWorkspace.didTerminateApplicationNotification, NSWorkspace.didHideApplicationNotification,
                     NSWorkspace.didUnhideApplicationNotification, NSWorkspace.activeSpaceDidChangeNotification,
                     NSWorkspace.didWakeNotification, NSWorkspace.screensDidWakeNotification] {
            changes.append(center.addObserver(forName: name, object: nil, queue: .main) { [weak self] note in
                guard let self = self else {return}
                if note.name == NSWorkspace.activeSpaceDidChangeNotification {
                    self.hide("切换桌面中")
                } else if note.name == NSWorkspace.didActivateApplicationNotification ||
                            note.name == NSWorkspace.didDeactivateApplicationNotification ||
                            note.name == NSWorkspace.didHideApplicationNotification ||
                            note.name == NSWorkspace.didTerminateApplicationNotification {
                    // Recompute the holes for foreground apps immediately, without
                    // lowering the exposed part of the shade behind the document.
                    self.trackingUntil = self.now + 0.5
                    self.tick()
                    return
                }
                self.queue(0.04)
            })
        }
        NotificationCenter.default.addObserver(self, selector: #selector(screensChanged),
            name: NSApplication.didChangeScreenParametersNotification, object: nil)
        tick()
    }
    @objc private func screensChanged() {
        trackingUntil = now + 0.45; queue(0.016)
    }
    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows: Bool) -> Bool {
        DispatchQueue.main.async { [weak self] in self?.popup() }
        return true
    }
    @objc private func tapped() {
        if NSApp.currentEvent?.type == .rightMouseUp || NSApp.currentEvent?.modifierFlags.contains(.control) == true {
            toggle()
        } else {popup()}
    }
    private func popup() {
        details.title = info
        if let b = status.button, b.window?.isVisible == true {
            itemMenu.popUp(positioning: nil, at: .init(x: 0, y:b.bounds.height + 4), in: b)
        } else {
            itemMenu.popUp(positioning: nil, at: NSEvent.mouseLocation, in: nil)
        }
    }
    private func configure() {
        if let b = status.button {
            b.title = "灰"
            b.image = NSImage(systemSymbolName: enabled ? "circle.lefthalf.filled" : "circle",
                              accessibilityDescription: nil)
            b.toolTip = "网盘中性灰 · " + (enabled ? tintDescription : "已暂停") + "\n左键选档，右键切换原色"
        }
        let menu = NSMenu()
        menu.addItem(withTitle:"网盘中性灰   ·   4T影音工作室", action:nil, keyEquivalent:"")
        details = menu.addItem(withTitle:info, action:nil, keyEquivalent:"")
        menu.addItem(.separator())
        for (gray, name) in levels {
            let option = menu.addItem(withTitle:name, action:#selector(choose(_:)), keyEquivalent:"")
            option.target = self
            option.tag = gray
            option.state = enabled && gray == value ? .on : .off
            option.image = NSImage(size:NSSize(width:22,height:16), flipped:false) { _ in
                let swatch = NSBezierPath(roundedRect:.init(x:1,y:1,width:20,height:14), xRadius:4, yRadius:4)
                NSColor(srgbRed:CGFloat(gray)/255,green:CGFloat(gray)/255,blue:CGFloat(gray)/255,alpha:1).setFill()
                swatch.fill()
                NSColor.labelColor.withAlphaComponent(0.18).setStroke()
                swatch.stroke()
                return true
            }
        }
        menu.addItem(.separator())
        menu.addItem(withTitle: enabled ? "暂停，查看原色" : "恢复" + tintDescription, action:#selector(toggle), keyEquivalent:"").target = self
        menu.addItem(withTitle:"右键菜单栏图标可快速切换", action:nil, keyEquivalent:"")
        menu.addItem(.separator())
        menu.addItem(withTitle:"退出并恢复原色",action:#selector(quit),keyEquivalent:"q").target = self
        itemMenu = menu
        shade.alphaValue = Position.shade(value)
    }
    @objc private func choose(_ sender: NSMenuItem) {
        value = sender.tag
        defaults.set(value, forKey:"Brightness")
        enabled = true; configure(); tick()
    }
    @objc private func toggle() {
        enabled.toggle(); configure(); tick()
    }
    @objc private func quit(){ NSApp.terminate(nil) }

    private func queue(_ delay: Double) {
        timer?.invalidate()
        let t = Timer(timeInterval:delay, repeats:false) { [weak self] _ in self?.tick() }
        t.tolerance = min(0.08, delay*0.2)
        RunLoop.main.add(t, forMode:.common)
        timer = t
    }
    private func hide(_ message: String) {
        if shade.isVisible {
            if monitoring {gaps += 1; stats()}
            shade.orderOut(nil)
        }
        lastOrder = -1
        lastProfile = ""
        report(message)
    }
    private func stats() {
        let summary = "检查次数 \(checks) · 首次显示后重新置前 \(lifts) · 撤层 \(gaps)"
        log.debug("\(summary, privacy: .private)")
    }
    private func track(_ active: Bool) {
        if active != monitoring {
            if monitoring {stats()}
            monitoring = active
            checks = 0
            lifts = 0
            gaps = 0
        }
    }
    private func windows() -> [Entry] {
        let rows = CGWindowListCopyWindowInfo([.optionOnScreenOnly,.excludeDesktopElements],
                                               kCGNullWindowID) as? [[String:Any]] ?? []
        // Only use numeric window geometry, owner PID and stacking. No titles or pixel data.
        return rows.compactMap(Entry.init)
    }
    private func tick() {
        timer?.invalidate()
        guard enabled else {hide("已暂停"); return}
        if owner?.isTerminated != false {
            owner = NSRunningApplication.runningApplications(withBundleIdentifier: netdiskID).first { !$0.isTerminated }
            targetID = nil; previousTarget = nil
        }
        track(owner?.isTerminated == false && enabled)
        guard let app = owner, !app.isHidden, let first = NSScreen.screens.first else {
            hide("等待百度网盘窗口"); queue(3); return
        }
        let list = windows()
        let pid = app.processIdentifier
        if let pinned = targetID, !list.contains(where: {$0.pid == pid && $0.id == pinned}) {
            // Electron can replace the window during a page transition. Never
            // rebind a minimized window to a different-size dialog or player.
            if let old = previousTarget, let replacement = Position.replacement(in:list, previous:old) {
                targetID = replacement.id
            } else if let records = CGWindowListCopyWindowInfo(.optionIncludingWindow, pinned) as? [[String:Any]],
                      !records.contains(where: {($0[kCGWindowOwnerPID as String] as? Int32) == pid}) {
                targetID = nil
            }
        }
        guard let target = Position.main(in:list, pid:pid, pinned:targetID) else {
            hide("等待网盘主窗口"); queue(live ? 0.4 : 1.25);return
        }
        targetID = target.id
        previousTarget = target
        let f = target.appKitFrame(primaryHeight:first.frame.maxY)
        let held = NSEvent.pressedMouseButtons & 1 == 1
        let ownID = CGWindowID(truncatingIfNeeded:shade.windowNumber)
        let cuts = Position.cuts(list, target:target, ownPID:ProcessInfo.processInfo.processIdentifier)
        let parts = Position.visible(target.rect, excluding:cuts)
        if parts.isEmpty {
            hide("等待网盘窗口露出"); queue(live ? 0.12 : 0.45);return
        }
        let level = NSWindow.Level(rawValue:Position.overlayLevel)
        let changed = shade.level != level
        let moved = f != lastBox || !Position.sameSurface(shade.frame, f)
        let newPanel = !shade.isVisible
        if moved || changed || newPanel || held {trackingUntil = now + 0.32}
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        if moved {
            lastBox = f
            lastFrameUpdate = now
            shade.setFrame(f, display:false)
            let full = NSScreen.screens.contains {$0.frame == f}
            shade.contentView?.layer?.cornerRadius = full ? 0 : 15
        }
        shade.cover(parts)
        if changed {shade.level = level}
        if newPanel {
            shade.orderFrontRegardless()
            lastOrder = now
        }
        CATransaction.commit()
        if changed || moved || newPanel {
            shade.displayIfNeeded()
            CATransaction.flush()
            queue(0.035)
            return
        }
        let interval: TimeInterval = (held || now < trackingUntil) ? 0.025 : (live ? 0.14 : 0.09)
        let panel = list.first { $0.id == ownID && $0.pid == ProcessInfo.processInfo.processIdentifier }
        let aligned = panel.map { Position.sameSurface($0.rect, target.rect) } ?? false
        let above = (list.firstIndex {$0.id == ownID} ?? Int.max) < (list.firstIndex {$0.id == target.id} ?? 0)
        // Never blank the panel if a compositor sample is stale. A geometry
        // change is corrected in place, not by ordering the panel out and back in.
        if !above && now - lastOrder > 0.12 {
            if monitoring {lifts += 1}
            shade.orderFrontRegardless()
            lastOrder = now
        } else if !aligned && now - lastFrameUpdate > 0.12 {
            shade.setFrame(f, display:true)
            lastFrameUpdate = now
        }
        if monitoring {
            checks += 1
            if checks == 1 || checks % 300 == 0 { stats() }
        }
        let verified = aligned && above && shade.painted && shade.ignoresMouseEvents &&
            abs(shade.alphaValue - Position.shade(value)) < 0.01
        let check = "前台 \(live) · 层级 \(panel?.level ?? -1) · 对齐 \(aligned) · 位于上方 \(above) · 穿透 \(shade.ignoresMouseEvents) · 已绘制 \(shade.painted) · 完整覆盖 \(cuts.isEmpty)"
        if check != lastProfile {
            lastProfile = check
            log.debug("\(check, privacy: .private)")
        }
        report(verified ? "已生效   ·   \(Int(f.width)) × \(Int(f.height))" : "正在对齐窗口")
        queue(interval)
    }
}
let app = NSApplication.shared
app.setActivationPolicy(.accessory)
private let delegate = GrayApp()
app.delegate = delegate
app.run()
