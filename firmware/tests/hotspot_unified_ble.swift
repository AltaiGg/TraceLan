// macOS smoke test for unified hotspot control. Use one idle ESP32-Probe with its hotspot off.
import CoreBluetooth
import Foundation
let service = CBUUID(string: "01000000-7645-5350-3332-2d50524f4253")
let rx = CBUUID(string: "20000000-7645-5350-3332-2d50524f4253")
let tx = CBUUID(string: "21000000-7645-5350-3332-2d50524f4253")
final class Reader: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    var central: CBCentralManager!
    var device: CBPeripheral?
    var writeCharacteristic: CBCharacteristic?
    var frame = Data()
    var finished = false
    var step = 0
    let commands: [UInt8] = [10,9,10,9,9,10,9,10]
    let sequences: [UInt8] = [42,43,44,45,45,46,47,48]
    var firstOn = Data()
    let bodies = ["{}", #"{"on":1}"#, "{}", #"{"on":true}"#, #"{"on":true}"#, "{}", #"{"on":false}"#, "{}"]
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
    func centralManager(_ manager: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        if finished && error == nil {
            print("PASS: invalid parameter rejected, request replay identical, hotspot off, BLE disconnected")
            exit(0)
        }
        print("FAIL: BLE disconnected before test completed")
        exit(12)
    }
    func centralManager(_ manager: CBCentralManager, didConnect peripheral: CBPeripheral) {
        peripheral.discoverServices([service])
    }
    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        guard let match = peripheral.services?.first(where: { $0.uuid == service }), error == nil else { exit(3) }
        peripheral.discoverCharacteristics([rx, tx], for: match)
    }
    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        guard let write = service.characteristics?.first(where: { $0.uuid == rx }),
              let notify = service.characteristics?.first(where: { $0.uuid == tx }), error == nil else { exit(4) }
        writeCharacteristic = write
        peripheral.setNotifyValue(true, for: notify)
    }
    func peripheral(_ peripheral: CBPeripheral, didUpdateNotificationStateFor characteristic: CBCharacteristic, error: Error?) {
        guard characteristic.isNotifying, let write = writeCharacteristic, error == nil else { exit(5) }
        send(peripheral, write)
    }
    func send(_ peripheral: CBPeripheral, _ write: CBCharacteristic) {
        let body = Array(bodies[step].utf8)
        peripheral.writeValue(Data([0xa5, commands[step], sequences[step], UInt8(body.count), 0] + body), for: write, type: .withResponse)
    }
    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard characteristic.uuid == tx, let payload = characteristic.value, error == nil else { exit(7) }
        frame.append(payload)
        guard frame.count >= 6 else { return }
        let n = Int(frame[4]) + Int(frame[5]) * 256
        guard n <= 4096, frame.count <= 6+n else { exit(8) }
        if frame.count < 6+n { return }
        guard Array(frame.prefix(4)) == [0xa5, commands[step] | 0x80, sequences[step], step == 1 ? 1 : 0],
              let fields = (try? JSONSerialization.jsonObject(with: frame.dropFirst(6))) as? [String: Any],
              let write = writeCharacteristic, (step == 1 || fields["control"] as? Bool == true) else { exit(9) }
        if step == 3 { firstOn = frame }
        if step == 4 && frame != firstOn { exit(11) }
        if commands[step] == 10 {
            guard fields["on"] as? Bool == (step == 5), fields["busy"] as? Bool == false,
                  fields["error"] as? Int == 0 else { print("FAIL: unexpected hotspot state for step \(step)"); exit(10) }
        }
        if step < 7 {
            step += 1
            frame.removeAll()
            DispatchQueue.main.asyncAfter(deadline: .now() + 1) { self.send(peripheral, write) }
            return
        }
        finished = true
        central.cancelPeripheralConnection(peripheral)
    }
}
let reader = Reader()
reader.central = CBCentralManager(delegate: reader, queue: nil)
DispatchQueue.main.asyncAfter(deadline: .now() + 15) { print("FAIL: unified hotspot check did not finish within 15 seconds"); exit(6) }
RunLoop.main.run()
