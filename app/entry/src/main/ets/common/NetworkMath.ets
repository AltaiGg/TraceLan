import { NetworkSnapshot } from './ProbeStore';
export interface HostIdentity { ip: string; mac: string; }
export interface SubnetInfo { network: string; broadcast: string; prefix: number; first: string; last: string; hosts: number; }
export function ipv4Number(value: string): number {
  const parts = value.split('.');
  if (parts.length !== 4 || parts.some(p => !/^\d{1,3}$/.test(p) || Number(p) > 255)) throw new Error('IPv4 地址无效');
  let result: number = 0;
  for (const part of parts) result = (result * 256 + Number(part)) >>> 0;
  return result;
}
export function ipv4Text(value: number): string {
  return [(value >>> 24) & 255, (value >>> 16) & 255, (value >>> 8) & 255, value & 255].join('.');
}
export function subnetInfo(ip: string, mask: string): SubnetInfo {
  const address = ipv4Number(ip); const bits = ipv4Number(mask); const inverse = (~bits) >>> 0;
  if ((inverse & ((inverse + 1) >>> 0)) !== 0) throw new Error('掩码必须连续');
  let prefix: number = 0;
  for (let bit: number = 31; bit >= 0; bit--) if ((bits >>> bit) & 1) prefix++;
  const network: number = (address & bits) >>> 0; const broadcast: number = (network | inverse) >>> 0;
  const small: boolean = prefix >= 31;
  return { network: ipv4Text(network), broadcast: ipv4Text(broadcast), prefix: prefix, first: ipv4Text(small ? network : network + 1), last: ipv4Text(small ? broadcast : broadcast - 1), hosts: small ? inverse + 1 : inverse - 1 };
}
export function defaultScanRange(ip: string, mask: string): string[] {
  const subnet = subnetInfo(ip, mask);
  if (subnet.prefix === 0 || subnet.prefix > 30) return ['', ''];
  const first = ipv4Number(subnet.first);
  const last = ipv4Number(subnet.last);
  const address = ipv4Number(ip);
  // For larger subnets, start with the 1024-address block containing the probe.
  const start = first + Math.floor((address - first) / 1024) * 1024;
  return [ipv4Text(start), ipv4Text(Math.min(start + 1023, last))];
}
export function validateScanRange(start: string, end: string, ip: string, mask: string): void {
  if (ipv4Number(ip) === 0) throw new Error('探针以太网尚未获取地址');
  const subnet = subnetInfo(ip, mask);
  if (subnet.prefix === 0 || subnet.prefix > 30) throw new Error('当前掩码不支持范围扫描');
  const first = ipv4Number(start.trim());
  const last = ipv4Number(end.trim());
  if (first > last) throw new Error('起始 IP 不能晚于结束 IP');
  if (first < ipv4Number(subnet.first) || last > ipv4Number(subnet.last)) {
    throw new Error('扫描范围须在当前网段的可用地址内');
  }
  if (last - first >= 1024) throw new Error('扫描范围最多包含 1024 个地址');
  const firstOctet = first >>> 24;
  const lastOctet = last >>> 24;
  if (firstOctet === 0 || firstOctet === 127 || lastOctet === 127 || lastOctet >= 224) {
    throw new Error('扫描范围须使用可用的单播 IPv4 地址');
  }
}
export function snapshotHosts(snapshot: NetworkSnapshot): Map<string, string> {
  validateScanRange(snapshot.scanStart, snapshot.scanEnd, snapshot.ip.trim(), snapshot.mask.trim());
  const first = ipv4Number(snapshot.scanStart.trim());
  const last = ipv4Number(snapshot.scanEnd.trim());
  const rows = JSON.parse(snapshot.hosts) as HostIdentity[];
  if (!Array.isArray(rows)) throw new Error('设备记录格式错误');
  const hosts = new Map<string, string>();
  for (const row of rows) {
    if (!row || typeof row.ip !== 'string' || typeof row.mac !== 'string' ||
        !/^([0-9a-f]{2}:){5}[0-9a-f]{2}$/i.test(row.mac)) throw new Error('设备记录格式错误');
    const address = ipv4Number(row.ip);
    if (address < first || address > last) throw new Error('设备地址超出扫描范围');
    const ip = ipv4Text(address);
    if (hosts.has(ip)) throw new Error('设备记录地址重复');
    hosts.set(ip, row.mac.toUpperCase());
  }
  return hosts;
}

export function previousCompleteScan(history: NetworkSnapshot[], index: number): NetworkSnapshot | undefined {
  const current = history[index];
  if (!current?.scanComplete) return undefined;
  try {
    snapshotHosts(current);
    const subnet = subnetInfo(current.ip.trim(), current.mask.trim());
    const first = ipv4Number(current.scanStart.trim());
    const last = ipv4Number(current.scanEnd.trim());
    for (let i = index + 1; i < history.length; i++) {
      const candidate = history[i];
      if (!candidate.scanComplete) continue;
      try {
        const previous = subnetInfo(candidate.ip.trim(), candidate.mask.trim());
        if (previous.network !== subnet.network || previous.prefix !== subnet.prefix ||
          ipv4Number(candidate.scanStart.trim()) !== first || ipv4Number(candidate.scanEnd.trim()) !== last) continue;
        snapshotHosts(candidate);
        return candidate;
      } catch (err) { continue; }
    }
  } catch (err) { return undefined; }
  return undefined;
}

function normalizeSnapshotIpv4(value: string): string {
  const trimmed = value.trim();
  try { return ipv4Text(ipv4Number(trimmed)); }
  catch (err) { return trimmed; }
}

function snapshotAddress(value: string): string {
  const address = normalizeSnapshotIpv4(value);
  return address === '0.0.0.0' ? '未获取' : address || '未提供';
}

export function compareSnapshots(before: NetworkSnapshot, after: NetworkSnapshot): string {
  const changes: string[] = [];
  const previousIp = normalizeSnapshotIpv4(before.ip);
  const currentIp = normalizeSnapshotIpv4(after.ip);
  const previousMask = normalizeSnapshotIpv4(before.mask);
  const currentMask = normalizeSnapshotIpv4(after.mask);
  if (previousIp !== currentIp) changes.push('探针 IP：' + previousIp + ' → ' + currentIp);
  if (previousMask !== currentMask) changes.push('掩码：' + previousMask + ' → ' + currentMask);
  const previousGateway = snapshotAddress(before.gateway);
  const currentGateway = snapshotAddress(after.gateway);
  if (previousGateway !== currentGateway) changes.push('网关：' + previousGateway + ' → ' + currentGateway);
  const previousDns = snapshotAddress(before.dns);
  const currentDns = snapshotAddress(after.dns);
  if (previousDns !== currentDns) changes.push('DNS：' + previousDns + ' → ' + currentDns);
  try {
    const aNet = subnetInfo(before.ip.trim(), before.mask.trim()); const bNet = subnetInfo(after.ip.trim(), after.mask.trim());
    const sameSubnet = aNet.network === bNet.network && aNet.prefix === bNet.prefix;
    if (!before.scanComplete || !after.scanComplete || !before.scanStart || !before.scanEnd || !after.scanStart || !after.scanEnd) {
      changes.push('设备差异未比较：至少一条记录缺少完整扫描');
    } else if (!sameSubnet) {
      changes.push('设备差异未比较：两次接入的网段不同');
    } else if (ipv4Number(before.scanStart.trim()) !== ipv4Number(after.scanStart.trim()) ||
      ipv4Number(before.scanEnd.trim()) !== ipv4Number(after.scanEnd.trim())) {
      changes.push('设备差异未比较：两次扫描的地址范围不同');
    } else {
      const oldMap = snapshotHosts(before);
      const newMap = snapshotHosts(after);
      newMap.forEach((mac: string, ip: string) => {
        const previous = oldMap.get(ip);
        if (!previous) changes.push('本次新发现：' + ip + ' ' + mac);
        else if (previous !== mac) changes.push('MAC 变化：' + ip + ' ' + previous + ' → ' + mac);
      });
      oldMap.forEach((_mac: string, ip: string) => {
        if (!newMap.has(ip)) changes.push('本次未再发现：' + ip + '（不等于离线）');
      });
    }
  } catch (err) {
    changes.push('设备差异未比较：快照地址或设备记录无法读取');
  }
  return changes.length ? changes.join('\n') : '所比较的网络参数和设备记录一致';
}

export interface BoardAccess { ip: string; mask: string; gw: string; uptime: number; }
interface BoardAccessResponse { rows: BoardAccess[]; }
export function boardAccessRows(payload: string): BoardAccess[] {
  const data = JSON.parse(payload) as BoardAccessResponse;
  if (!data || !Array.isArray(data.rows) || data.rows.length > 8) throw new Error('接入记录格式错误');
  let previous: number = 0xffffffff;
  for (const row of data.rows) {
    if (!row || !Number.isInteger(row.uptime) || row.uptime < 0 || row.uptime > previous ||
      typeof row.ip !== 'string' || typeof row.mask !== 'string' || typeof row.gw !== 'string' ||
      !ipv4Number(row.ip)) throw new Error('接入记录字段错误');
    subnetInfo(row.ip, row.mask);
    ipv4Number(row.gw);
    previous = row.uptime;
  }
  return data.rows;
}
