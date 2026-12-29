// Read-only macOS BLE check. Exit 7 means the probe has no active DHCP lease.
import CoreBluetooth
import Foundation
let service = CBUUID(string: "01000000-7645-5350-3332-2d50524f4253")
let status = CBUUID(string: "0a000000-7645-5350-3332-2d50524f4253")
final class Reader: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    var central: CBCentralManager!
    var device: CBPeripheral?
    let waitForLease = CommandLine.arguments.contains("--wait")
    var firstSample: TimeInterval?
    func centralManagerDidUpdateState(_ manager: CBCentralManager) {
        if manager.state == .poweredOn { manager.scanForPeripherals(withServices: nil) }
        else if manager.state != .unknown && manager.state != .resetting {
            print("Bluetooth state: \(manager.state.rawValue)"); exit(2)
        }
    }
    func centralManager(_ manager: CBCentralManager, didDiscover peripheral: CBPeripheral, advertisementData: [String: Any], rssi RSSI: NSNumber) {
        guard peripheral.name?.hasPrefix("ESP32-Probe") == true || (advertisementData[CBAdvertisementDataLocalNameKey] as? String)?.hasPrefix("ESP32-Probe") == true else { return }
        manager.stopScan()
        device = peripheral
        peripheral.delegate = self
        manager.connect(peripheral)
    }
    func centralManager(_ manager: CBCentralManager, didConnect peripheral: CBPeripheral) {
        peripheral.discoverServices([service])
    }
    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        guard let match = peripheral.services?.first(where: { $0.uuid == service }), error == nil else { exit(3) }
        peripheral.discoverCharacteristics([status], for: match)
    }
    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        guard let match = service.characteristics?.first(where: { $0.uuid == status }), error == nil else { exit(4) }
        peripheral.readValue(for: match)
    }
    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard let payload = characteristic.value, error == nil,
              let fields = (try? JSONSerialization.jsonObject(with: payload)) as? [String: Any] else { exit(5) }
        guard let up = fields["up"] as? Bool, let configured = fields["static"] as? Bool,
              let lease = fields["lease_seconds"] as? Int, let uptime = fields["uptime"] as? Int else { exit(5) }
        let state = !up ? "interface down" : configured ? "static addressing" : lease > 0 ? "DHCP lease present" : "waiting for DHCP lease"

        let ready = up && !configured && lease > 0
        let now = ProcessInfo.processInfo.systemUptime
        if firstSample == nil { firstSample = now }
        let elapsed = now - (firstSample ?? now)
        let timestamp = ISO8601DateFormatter().string(from: Date())
        print("\(timestamp) +\(String(format: "%.2f", elapsed))s Ethernet: \(state); lease=\(lease)s; uptime=\(uptime)s")

        if waitForLease && !ready && !configured && elapsed < 30 {
            DispatchQueue.main.asyncAfter(deadline: .now() + 1) { peripheral.readValue(for: characteristic) }
            return
        }
        if waitForLease { print("Observation time: \(Int(elapsed))s") }
        central.cancelPeripheralConnection(peripheral)
        exit(ready ? 0 : 7)
    }
}
let reader = Reader()
reader.central = CBCentralManager(delegate: reader, queue: nil)
DispatchQueue.main.asyncAfter(deadline: .now() + 15) {
    if reader.firstSample == nil { print("No status within 15 seconds"); exit(6) }
}
DispatchQueue.main.asyncAfter(deadline: .now() + 50) { print("BLE observation timed out"); exit(6) }
RunLoop.main.run()
