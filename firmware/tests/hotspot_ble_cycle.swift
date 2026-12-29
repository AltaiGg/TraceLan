// macOS BLE hotspot and health admission check. Run with one idle ESP32-Probe nearby.
import CoreBluetooth
import Foundation
let service = CBUUID(string: "01000000-7645-5350-3332-2d50524f4253")
let status = CBUUID(string: "05000000-7645-5350-3332-2d50524f4253")
let rx = CBUUID(string: "20000000-7645-5350-3332-2d50524f4253")
let tx = CBUUID(string: "21000000-7645-5350-3332-2d50524f4253")
final class Reader: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    var central: CBCentralManager!
    var device: CBPeripheral?
    var phase = 0
    var controls: CBCharacteristic?
    var request: CBCharacteristic?
    var notifications: CBCharacteristic?
    var busyVerified = false
    var admissionError = false
    func centralManagerDidUpdateState(_ manager: CBCentralManager) {
        if manager.state == .poweredOn { manager.scanForPeripherals(withServices: nil) }
        else if manager.state != .unknown && manager.state != .resetting {
            print("Bluetooth state: \(manager.state.rawValue)"); exit(2)
        }
    }
    func centralManager(_ manager: CBCentralManager, didDiscover peripheral: CBPeripheral, advertisementData: [String: Any], rssi RSSI: NSNumber) {
        guard peripheral.name == "ESP32-Probe" || (advertisementData[CBAdvertisementDataLocalNameKey] as? String) == "ESP32-Probe" else { return }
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
        peripheral.discoverCharacteristics([status, rx, tx], for: match)
    }
    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        guard let match = service.characteristics?.first(where: { $0.uuid == status }), error == nil else { exit(4) }
        controls = match
        request = service.characteristics?.first { $0.uuid == rx }
        notifications = service.characteristics?.first { $0.uuid == tx }
        peripheral.readValue(for: match)
    }
    func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?) {
        if let error = error { print("FAIL: hotspot write rejected: \(error)"); exit(9) }
    }
    func peripheral(_ peripheral: CBPeripheral, didUpdateNotificationStateFor characteristic: CBCharacteristic, error: Error?) {
        guard error == nil, characteristic.isNotifying, let write = request else { exit(11) }
        let body = Array(#"{"op":"start","ip":"0.0.0.0","ports":[],"full":true}"#.utf8)
        peripheral.writeValue(Data([0xa5, 0x16, 42, UInt8(body.count), 0] + body), for: write, type: .withResponse)
    }
    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        if characteristic.uuid == tx {
            guard let controls else { exit(12) }
            busyVerified = true
            admissionError = characteristic.value.map { Array($0.prefix(4)) != [0xa5, 0x96, 42, 3] } ?? true
            peripheral.readValue(for: controls)
            return
        }
        guard let payload = characteristic.value, error == nil,
              let fields = (try? JSONSerialization.jsonObject(with: payload)) as? [String: Any] else { exit(5) }
        guard fields["error"] as? Int == 0, let on = fields["on"] as? Bool,
              let busy = fields["busy"] as? Bool else { print("FAIL: hotspot error code=\(fields["error"] ?? "missing"), phase=\(phase), on=\(fields["on"] ?? "missing")"); exit(7) }
        if busy || (phase > 0 && on != (phase == 1)) {
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) { peripheral.readValue(for: characteristic) }
            return
        }
        if phase == 0 && on { print("Hotspot already in use; leaving it on"); exit(8) }
        if phase == 1 && !busyVerified {
            guard let notifications else { exit(13) }
            peripheral.setNotifyValue(true, for: notifications)
            return
        }
        if phase < 2 {
            phase += 1
            peripheral.writeValue(Data([phase == 1 ? 1 : 0]), for: characteristic, type: .withResponse)
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) { peripheral.readValue(for: characteristic) }
            return
        }
        if admissionError { print("FAIL: expected health admission busy; hotspot closed"); exit(14) }
        print("PASS: hotspot active rejects health admission; BLE can still close hotspot")
        central.cancelPeripheralConnection(peripheral)
        exit(0)
    }
}
let reader = Reader()
reader.central = CBCentralManager(delegate: reader, queue: nil)
DispatchQueue.main.asyncAfter(deadline: .now() + 15) { print("No status within 15 seconds"); exit(6) }
RunLoop.main.run()
