import { ble } from '@kit.ConnectivityKit';
import { probeRequest, ProbeResponse, ProbeResponseStream } from './ProbeFrame';
const SERVICE: string = '01000000-7645-5350-3332-2d50524f4253';
const RX: string = '20000000-7645-5350-3332-2d50524f4253';
const TX: string = '21000000-7645-5350-3332-2d50524f4253';
export class ProbeTransport {
  private busy: WeakSet<ble.GattClientDevice> = new WeakSet();
  private sequences: WeakMap<ble.GattClientDevice, number> = new WeakMap();
  private tainted: WeakSet<ble.GattClientDevice> = new WeakSet();
  async request(client: ble.GattClientDevice, current: () => boolean, command: number, payload: string = '{}'): Promise<ProbeResponse> {
    if (!current()) throw new Error('蓝牙会话已变化');
    if (this.tainted.has(client)) throw new Error('上一请求未确认结束，请重新连接');
    if (this.busy.has(client)) throw new Error('统一协议请求尚未结束');
    const sequence: number = this.sequences.get(client) ?? 0;
    const frame = probeRequest(command, sequence, payload);
    const stream = new ProbeResponseStream(command, sequence);
    this.busy.add(client);
    let timer: number = -1;
    let active: boolean = true;
    let writeStarted: boolean = false;
    let finalChunkStarted: boolean = false;
    let writeComplete: boolean = false;
    let response: ProbeResponse | undefined;
    let listening: boolean = false;
    let tx: ble.BLECharacteristic | undefined = undefined;
    let handler: (value: ble.BLECharacteristic) => void = () => {};
    try {
      return await new Promise<ProbeResponse>((resolve, reject) => {
        const fail = (message: string): void => { if (active) { active = false; if (writeStarted) this.tainted.add(client); reject(new Error(message)); } };
        timer = setTimeout(() => fail(writeStarted ? '统一协议响应超时，请重新连接后重试' :
          '蓝牙准备超时，请重试'), 6000);
        const finish = (): void => {
          if (!active || !writeComplete || !response) return;
          if (!current()) { fail('蓝牙会话已变化，响应已丢弃'); return; }
          active = false;
          resolve(response);
        };
        handler = (value: ble.BLECharacteristic): void => {
          if (!active || !finalChunkStarted || response) return;
          if (!current()) { fail('蓝牙会话已变化，响应已丢弃'); return; }
          if (value.serviceUuid.toLowerCase() !== SERVICE || value.characteristicUuid.toLowerCase() !== TX) return;
          try {
            response = stream.feed(new Uint8Array(value.characteristicValue), Date.now());
            finish();
          } catch (err) { fail('统一协议响应格式或请求关联无效'); }
        };
        const send = async (): Promise<void> => {
          const services = await client.getServices();
          if (!active || !current()) { fail('蓝牙会话已变化'); return; }
          const service = services.find(item => item.serviceUuid.toLowerCase() === SERVICE);
          const rx = service?.characteristics.find(item => item.characteristicUuid.toLowerCase() === RX);
          tx = service?.characteristics.find(item => item.characteristicUuid.toLowerCase() === TX);
          if (!rx || !tx) { fail('固件未提供统一协议特征'); return; }
          client.on('BLECharacteristicChange', handler); listening = true;
          await client.setCharacteristicChangeNotification(tx, true);
          if (!active) return;
          if (!active || !current()) { fail('蓝牙会话已变化'); return; }
          for (let offset: number = 0; offset < frame.length; offset += 20) {
            if (!active || !current()) { fail('蓝牙会话已变化'); return; }
            rx.characteristicValue = frame.slice(offset, offset + 20).buffer as ArrayBuffer;
            if (!writeStarted) {
              writeStarted = true;
              this.sequences.set(client, (sequence + 1) & 255);
            }
            finalChunkStarted = offset + 20 >= frame.length;
            await client.writeCharacteristicValue(rx, ble.GattWriteType.WRITE);
          }
          writeComplete = true;
          finish();
        };
        send().catch(() => fail(writeStarted ? '蓝牙写入未确认，请重新连接并核对结果' :
          '蓝牙准备失败，请重试'));
      });
    } finally {
      active = false; if (timer !== -1) clearTimeout(timer); stream.reset();
      if (listening) { try { client.off('BLECharacteristicChange', handler); } catch (err) {} }
      // Keep the CCCD enabled for this connection; each request owns only its callback.
      // Disabling asynchronously here could race the next request's subscription.
      this.busy.delete(client);
    }
  }
}
