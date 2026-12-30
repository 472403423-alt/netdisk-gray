import Foundation
import CoreGraphics

@main
struct Tests {
    static func main() {
        let r = CGRect(x:10, y:22, width:1708, height:1001)
        let main = Entry(id: 192, pid: 17, rect:r)
        let shade = Entry(id: 83, pid: 789, rect:r)
        let other = Entry(id: 295, pid: 41, rect:r.offsetBy(dx:-340,dy:-52))
        let popup = Entry(id: 278, pid:17, rect:CGRect(x:0,y:0,width:880,height:620))
        let otherBig = Entry(id:333,pid:17,rect:CGRect(x:0,y:0,width:1350,height:720))
        precondition(Position.main(in:[other,popup,main,otherBig],pid:17,pinned:nil)?.id == 192)
        precondition(Position.main(in:[popup,otherBig],pid:17,pinned:192) == nil)
        precondition(Position.main(in:[other,popup],pid:17,pinned:nil) == nil)
        precondition(Position.verify([other,shade,main],target:main,cover:83) == .correct)
        let shifted = Entry(id:83,pid:789,rect:r.offsetBy(dx:8,dy:0))
        precondition(Position.verify([shifted,main],target:main,cover:83) == .align)
        precondition(Position.uncovered([shade,main,other],target:main,cover:83))
        precondition(!Position.uncovered([other,shade,main],target:main,cover:83))
        precondition(!Position.uncovered([other,shade],target:main,cover:83))
        precondition(Position.uncovered([main,shade],target:main,cover:83))
        precondition(Position.verify([shade,other,main],target:main,cover:83) == .align)
        precondition(Position.verify([shade,other,main],target:main,cover:83,masked:true) == .correct)
        let testBox = CGRect(x:-30,y:45,width:100,height:100)
        let part = CGRect(x:-10,y:65,width:60,height:40)
        let clip = Position.visible(testBox, excluding:[part,part,CGRect(x:-50,y:45,width:70,height:50)])
        precondition(clip.reduce(CGFloat.zero){$0+$1.width*$1.height} == 6000)
        precondition(Position.visible(testBox, excluding:[testBox]).isEmpty)
        precondition(Position.visible(testBox, excluding:[CGRect(x:-30,y:45,width:100,height:20)]) ==
            [CGRect(x:0,y:0,width:100,height:80)])
        precondition(Position.verify([main,shade],target:main,cover:83) == .align)
        let pinned = Entry(id:83,pid:789,rect:r,level:Position.overlayLevel)
        precondition(pinned.level > main.level && Position.overlayLevel < 3)
        let replica = Entry(id:400,pid:17,rect:r.offsetBy(dx:-0.5,dy:0.5))
        precondition(Position.replacement(in:[popup,other,replica],previous:main)?.id == replica.id)
        precondition(Position.replacement(in:[popup,other,otherBig],previous:main) == nil)
        precondition(Position.cuts([pinned,other,main],target:main,ownPID:789) == [other.rect])
        precondition(Position.cuts([pinned,popup,main],target:main,ownPID:789) == [popup.rect])
        for i in 0..<500 {
            let inset = CGFloat(i % 6)
            let nav = Entry(id:501,pid:17,rect:r.insetBy(dx:inset,dy:inset))
            let stack = i % 2 == 0 ? [pinned,nav,main] : [pinned,main,nav]
            precondition(Position.cuts(stack,target:main,ownPID:789).isEmpty)
            precondition(Position.verify(stack,target:main,cover:83,masked:true) == .correct)
        }
        let elevated: [String:Any] = [kCGWindowNumber as String:NSNumber(value:83),
            kCGWindowOwnerPID as String:NSNumber(value:ProcessInfo.processInfo.processIdentifier),
            kCGWindowBounds as String:r.dictionaryRepresentation,kCGWindowLayer as String:NSNumber(value:1)]
        precondition(Entry(elevated)?.level == 1)
        var foreign = elevated
        foreign[kCGWindowOwnerPID as String] = NSNumber(value:999999)
        precondition(Entry(foreign) == nil)
        print("PASS: 500 navigation samples, raised panel, click-through surface, rebinding, background and foreign windows")
        precondition(Position.verify([other,shade],target:main,cover:83) == .inactive)
        precondition(main.appKitFrame(primaryHeight:1080).origin == CGPoint(x:10,y:57))
        let aux = Entry(id: 4, pid: 5, rect:CGRect(x:-1900, y:-1350, width:1600,height:900))
        precondition(aux.appKitFrame(primaryHeight:1080) == CGRect(x:-1900,y:1530,width:1600,height:900))
        for v in [192,160,128] {precondition(Int(((1-Position.shade(v))*255).rounded()) == v)}
        print("PASS: main window, minimized, modal, stacking, multiple displays and all three levels")
    }
}
