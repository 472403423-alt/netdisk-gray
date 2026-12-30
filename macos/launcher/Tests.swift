import Foundation

@main
struct Tests {
    static func main() {
        let main = "com.baidu.netdisk"
        var gate = LaunchGate()
        precondition(!gate.started("com.baidu.netdisk.helper", 4, grayRunning: false))
        precondition(!gate.started(nil, 6, grayRunning: false))
        precondition(!gate.started("com.apple.finder", 100, grayRunning: false))
        precondition(gate.started(main, 100, grayRunning: false))
        precondition(!gate.started(main, 100, grayRunning: true))
        precondition(!gate.ended(LaunchGate.gray, 101))
        precondition(!gate.ended("com.baidu.netdisk.helper", 100))
        precondition(!gate.ended(main, 301))
        precondition(gate.hasDisk)
        precondition(!gate.started(main, 100, grayRunning: false))
        precondition(gate.ended(main, 100))
        precondition(!gate.ended(main, 100))
        precondition(!gate.hasDisk)
        precondition(gate.started(main, 102, grayRunning: false))
        gate.ended(main, 102)
        precondition(!gate.started(main, 103, grayRunning: true))
        precondition(!gate.started(main, 103, grayRunning: false))
        gate.ended(main, 103)
        precondition(gate.started(main, 103, grayRunning: false))
        precondition(!gate.started(main, 104, grayRunning: true))
        precondition(!gate.ended(main, 103))
        precondition(gate.hasDisk)
        precondition(gate.ended(nil, 104))
        precondition(!gate.hasDisk)
        print("通过：主程序识别、重复通知、手动退出、重启、PID 复用、最后一个实例退出及通知缺失标识")
    }
}
