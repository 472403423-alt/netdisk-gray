import AppKit
// Draw an original split-disc mark, matching the Windows brightness control.
var icons = Data()
func sizeBytes(_ n: Int) -> Data {
    var big = UInt32(n).bigEndian
    return Data(bytes:&big, count:4)
}
for (key,side) in [("icp4",16),("icp5",32),("icp6",64),("ic07",128),("ic08",256),("ic09",512),("ic10",1024)] {
    let w = CGFloat(side)
    let rep = NSBitmapImageRep(bitmapDataPlanes:nil,pixelsWide:side,pixelsHigh:side,bitsPerSample:8,samplesPerPixel:4,hasAlpha:true,isPlanar:false,colorSpaceName:.deviceRGB,bytesPerRow:0,bitsPerPixel:0)!
    let gc=NSGraphicsContext(bitmapImageRep:rep)!
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current=gc
    let shape=NSBezierPath(roundedRect:NSRect(x:0.075*w,y:0.075*w,width:0.85*w,height:0.85*w),xRadius:0.194*w,yRadius:0.194*w)
    NSGradient(starting:.init(white:0.28,alpha:1),ending:.init(white:0.10,alpha:1))!.draw(in:shape, angle:-90)
    let rim = NSBezierPath(ovalIn: NSRect(x:0.19*w,y:0.19*w,width:0.62*w,height:0.62*w))
    NSColor(white:0.95,alpha:1).setFill()
    rim.fill()
    NSGraphicsContext.saveGraphicsState()
    NSBezierPath(rect:NSRect(x:w*0.5,y:0,width:w*0.5,height:w)).addClip()
    NSColor(white:0.51,alpha:1).setFill()
    NSBezierPath(ovalIn:NSRect(x:0.24*w,y:0.24*w,width:0.52*w,height:0.52*w)).fill()
    NSGraphicsContext.restoreGraphicsState()
    NSGraphicsContext.restoreGraphicsState()
    let bytes = rep.representation(using:.png,properties:[:])!
    icons.append(Data(key.utf8)); icons.append(sizeBytes(bytes.count+8)); icons.append(bytes)
}
let bundle = Data("icns".utf8) + sizeBytes(icons.count+8) + icons
try bundle.write(to:URL(fileURLWithPath:CommandLine.arguments[1]))
