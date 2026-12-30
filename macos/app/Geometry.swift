import Foundation
import CoreGraphics

struct Entry {
    let id: CGWindowID
    let pid: pid_t
    let rect: CGRect
    let level: Int
    var area: CGFloat { rect.width * rect.height }
    var possibleMain: Bool { level == 0 && rect.width >= 900 && rect.height >= 530 }
    init(id: CGWindowID, pid: pid_t, rect: CGRect, level: Int = 0) {
        self.id = id; self.pid = pid; self.rect = rect; self.level = level
    }
    init?(_ row: [String: Any]) {
        guard let number = row[kCGWindowNumber as String] as? UInt32,
              let pid = row[kCGWindowOwnerPID as String] as? Int32,
              let layer = row[kCGWindowLayer as String] as? Int,
              (layer == 0 || pid == ProcessInfo.processInfo.processIdentifier),
              (row[kCGWindowAlpha as String] as? Double ?? 1) > 0.01,
              let dict = row[kCGWindowBounds as String] as? NSDictionary,
              let frame = CGRect(dictionaryRepresentation: dict), !frame.isEmpty else { return nil }
        self.init(id: number, pid: pid, rect: frame, level: layer)
    }
    func appKitFrame(primaryHeight: CGFloat) -> NSRect {
        CGRect(x:rect.minX, y:primaryHeight-rect.maxY, width:rect.width, height:rect.height)
    }
}

enum Placement: Equatable { case inactive, align, correct }

struct Position {
    // One level above document windows prevents click-through from pushing the
    // shade behind the document, including a click while activating Netdisk.
    // Keep it below floating panels and menus, and mask obscured regions.
    static let overlayLevel = 1

    static func sameSurface(_ a: CGRect, _ b: CGRect) -> Bool {
        abs(a.minX-b.minX) <= 1 && abs(a.minY-b.minY) <= 1 &&
        abs(a.maxX-b.maxX) <= 1 && abs(a.maxY-b.maxY) <= 1
    }

    static func cuts(_ list: [Entry], target: Entry, ownPID: pid_t) -> [CGRect] {
        list.prefix { $0.id != target.id }.compactMap { row in
            guard row.pid != ownPID, row.level == 0, row.rect.intersects(target.rect) else {return nil}
            // Navigation can replace full-size surfaces or temporarily inset them.
            // Smaller dialogs and independently placed windows still get clipped.
            if row.pid == target.pid {
                let overlap = row.rect.intersection(target.rect)
                if overlap.width >= 0.96 * target.rect.width &&
                   overlap.height >= 0.96 * target.rect.height &&
                   row.area <= target.area * 1.08 { return nil }
            }
            return row.rect
        }
    }
    static func main(in list: [Entry], pid: pid_t, pinned: CGWindowID?) -> Entry? {
        let windows = list.filter { $0.pid == pid && $0.possibleMain }
        if let fixed = pinned { return windows.first { $0.id == fixed } }
        return windows.max { a, b in a.area < b.area }
    }

    static func replacement(in list: [Entry], previous: Entry) -> Entry? {
        list.first { $0.pid == previous.pid && $0.possibleMain && sameSurface($0.rect,previous.rect) }
    }

    // WindowServer gives front-to-back order. Keep normal windows in front of Baidu untouched.
    static func verify(_ list: [Entry], target: Entry, cover: CGWindowID, masked: Bool = false) -> Placement {
        guard let t = list.firstIndex(where: {$0.id == target.id}) else {return .inactive}
        guard let c = list.firstIndex(where: {$0.id == cover}), c < t else {return .align}
        guard sameSurface(list[c].rect, list[t].rect), sameSurface(list[t].rect, target.rect) else {return .align}
        if !masked && list[(c+1)..<t].contains(where: { $0.rect.intersects(target.rect) }) {return .align}
        return .correct
    }

    // Only bring the filter to the front if the target has no overlapping windows.
    static func uncovered(_ list: [Entry], target: Entry, cover: CGWindowID) -> Bool {
        guard let t = list.firstIndex(where: {$0.id == target.id}) else { return false }
        return !list[..<t].contains { $0.id != cover && $0.rect.intersects(target.rect) }
    }

    static func visible(_ box: CGRect, excluding covers: [CGRect]) -> [CGRect] {
        var pieces = [box]
        for cover in covers {
            var next = [CGRect]()
            for rect in pieces {
                let cut = rect.intersection(cover)
                if cut.isNull || cut.isEmpty {next.append(rect); continue}
                let strips = [
                    CGRect(x:rect.minX,y:rect.minY,width:rect.width,height:cut.minY-rect.minY),
                    CGRect(x:rect.minX,y:cut.maxY,width:rect.width,height:rect.maxY-cut.maxY),
                    CGRect(x:rect.minX,y:cut.minY,width:cut.minX-rect.minX,height:cut.height),
                    CGRect(x:cut.maxX,y:cut.minY,width:rect.maxX-cut.maxX,height:cut.height)]
                next.append(contentsOf:strips.filter { !$0.isEmpty })
            }
            if next.isEmpty || next.count > 1024 {return []}
            pieces = next
        }
        return pieces.map {CGRect(x:$0.minX-box.minX,y:box.maxY-$0.maxY,width:$0.width,height:$0.height)}
    }

    static func shade(_ value: Int) -> CGFloat {
        1 - CGFloat(min(220, max(122, value))) / 255
    }
}
