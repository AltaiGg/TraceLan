// macOS CoreBluetooth smoke test. Power one ESP32-Probe and leave Ethernet disconnected.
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
    var seq: UInt8 = 42
    var index = -1
    var task = 0
    var priorTasks = Set<Int>()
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
        request(peripheral, write, #"{"op":"start","ip":"0.0.0.0","ports":[],"full":true}"#)
    }
    func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?) {
        if let error = error { print("ATT write failed: \(error)"); exit(12) }
    }
    func request(_ peripheral: CBPeripheral, _ write: CBCharacteristic, _ json: String) {
        let body = Array(json.utf8)
        peripheral.writeValue(Data([0xa5, 0x16, seq, UInt8(body.count), 0] + body), for: write, type: .withResponse)
    }
    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard characteristic.uuid == tx, let payload = characteristic.value, error == nil else { exit(7) }
        frame.append(payload)
        guard frame.count >= 6 else { return }
        let n = Int(frame[4]) + Int(frame[5]) * 256
        guard n <= 4096, frame.count <= 6+n else { exit(8) }
        if frame.count < 6+n { return }
        guard Array(frame.prefix(4)) == [0xa5, 0x96, seq, 0],
              let fields = (try? JSONSerialization.jsonObject(with: frame.dropFirst(6))) as? [String: Any],
              let returnedTask = fields["task"] as? Int, let write = writeCharacteristic else { exit(9) }
        if index == -1 {
            guard priorTasks.insert(returnedTask).inserted else { exit(13) }
            task = returnedTask
        } else {
            guard returnedTask == task, fields["index"] as? Int == index, fields["state"] as? Int == 2,
                  fields["status"] as? Int == (index < 2 ? 4 : 6) else { print("Unexpected result at index \(index): \(fields)"); exit(10) }
        }
        if index < 5 {
            index += 1
            seq += 1
            frame.removeAll()
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) {
                self.request(peripheral, write, "{\"op\":\"read\",\"task\":\(self.task),\"index\":\(self.index)}")
            }
            return
        }
        print("PASS: full health check returned 2 link/address failures and 4 skipped checks")
        if priorTasks.count < 3 {
            index = -1
            seq += 1
            frame.removeAll()
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) {
                self.request(peripheral, write, #"{"op":"start","ip":"0.0.0.0","ports":[],"full":true}"#)
            }
            return
        }
        print("PASS: three distinct completed jobs on one BLE connection")

        central.cancelPeripheralConnection(peripheral)
        exit(0)
    }
}
let reader = Reader()
reader.central = CBCentralManager(delegate: reader, queue: nil)
DispatchQueue.main.asyncAfter(deadline: .now() + 15) { print("FAIL: BLE health checks did not finish within 15 seconds"); exit(6) }
RunLoop.main.run()
