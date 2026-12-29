import { util } from '@kit.ArkTS';
export interface ProbeResponse { command: number; sequence: number; status: number; payload: string; }
export function probeRequest(command: number, sequence: number, payload: string): Uint8Array {
  if (!Number.isInteger(command) || command < 1 || command > 127 || !Number.isInteger(sequence) || sequence < 0 || sequence > 255) throw new Error('命令或序号无效');
  const bytes: Uint8Array = new util.TextEncoder().encodeInto(payload);
  if (bytes.length > 4096) throw new Error('请求负载超过4096字节');
  const frame = new Uint8Array(5 + bytes.length);
  frame[0] = 0xa5; frame[1] = command; frame[2] = sequence; frame[3] = bytes.length & 255; frame[4] = bytes.length >> 8;
  frame.set(bytes, 5); return frame;
}
export function probeResponse(frame: Uint8Array, command: number, sequence: number): ProbeResponse {
  if (!Number.isInteger(command) || command < 1 || command > 127 || !Number.isInteger(sequence) || sequence < 0 || sequence > 255) throw new Error('期望命令或序号无效');
  if (frame.length < 6 || frame[0] !== 0xa5 || frame[1] !== (command | 0x80) || frame[2] !== sequence) throw new Error('响应头或请求关联无效');
  const length: number = frame[4] | (frame[5] << 8);
  if (length > 4096 || frame.length !== length + 6) throw new Error('响应长度无效');
  const payload: string = util.TextDecoder.create('utf-8', { fatal: true }).decodeWithStream(frame.slice(6));
  return { command: command, sequence: sequence, status: frame[3], payload: payload };
}

// One in-flight request per connection. Caller discards this object on disconnect.
export class ProbeResponseStream {
  private data: Uint8Array = new Uint8Array(4102);
  private used: number = 0;
  private expected: number = 0;
  private started: number = -1;
  private command: number;
  private sequence: number;
  constructor(command: number, sequence: number) { this.command = command; this.sequence = sequence; }
  reset(): void {
    this.data.fill(0); this.used = 0; this.expected = 0; this.started = -1;
  }
  expire(now: number): boolean {
    if (this.started >= 0 && (now < this.started || now - this.started >= 5000)) {
      this.reset(); return true;
    }
    return false;
  }
  feed(chunk: Uint8Array, now: number): ProbeResponse | undefined {
    if (!Number.isFinite(now) || now < 0 || this.expire(now)) {
      this.reset(); throw new Error('响应组装超时或时钟无效');
    }
    if (chunk.length === 0 || this.used + chunk.length > this.data.length) {
      this.reset(); throw new Error('响应分段长度无效');
    }
    if (this.started < 0) this.started = now;
    this.data.set(chunk, this.used); this.used += chunk.length;
    if ((this.used >= 1 && this.data[0] !== 0xa5) ||
      (this.used >= 2 && this.data[1] !== (this.command | 0x80)) ||
      (this.used >= 3 && this.data[2] !== this.sequence)) {
      this.reset(); throw new Error('响应请求关联无效');
    }
    if (this.used >= 6) {
      this.expected = 6 + (this.data[4] | (this.data[5] << 8));
      if (this.expected > this.data.length || this.used > this.expected) {
        this.reset(); throw new Error('响应负载长度无效');
      }
      if (this.used === this.expected) {
        try { return probeResponse(this.data.slice(0, this.used), this.command, this.sequence); }
        finally { this.reset(); }
      }
    }
    return undefined;
  }
}
