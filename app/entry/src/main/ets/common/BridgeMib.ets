export interface BridgeDatum { oid: string; value: string; type: number; truncated: boolean; }
export interface BridgeRow { mac: string; port: string; index: string; status: string; }

const bridgeRoots: string[] = ['1.3.6.1.2.1.17.4.3.1.2', '1.3.6.1.2.1.17.4.3.1.3', '1.3.6.1.2.1.17.1.4.1.2'];

export function bridgeWalkRoot(column: number): string {
  return bridgeRoots[column];
}

export function bridgeInventory(rows: BridgeDatum[]): BridgeRow[] {
  const indices = new Map<string, string>();
  const states = new Map<string, string>();
  for (const row of rows) {
    const index = bridgeInterfaceForQuery(row.oid, row.type, row.value, row.truncated);
    if (index) indices.set(row.oid.substring(bridgeRoots[2].length + 1), index);
    if (!row.truncated && row.oid.startsWith(bridgeRoots[1] + '.')) {
      const label = bridgeValueLabel(row.oid, row.type, row.value);
      if (label) states.set(row.oid.substring(bridgeRoots[1].length + 1), label);
    }
  }
  const result: BridgeRow[] = [];
  for (const row of rows) {
    const port = bridgePortForMapping(row.oid, row.type, row.value, row.truncated);
    if (!port) continue;
    const suffix = row.oid.substring(bridgeRoots[0].length + 1);
    const mac = suffix.split('.').map((part: string): string => Number(part).toString(16).padStart(2, '0')).join(':').toUpperCase();
    result.push({ mac: mac, port: port, index: indices.get(port) ?? '', status: states.get(suffix) ?? '' });
  }
  return result;
}

export function parseUnicastMac(mac: string): number[] {
  const input = mac.trim();
  const compact = /^(?:[0-9a-f]{4}\.){2}[0-9a-f]{4}$/i.test(input) ?
    input.replace(/\./g, '') : input;
  const parts: string[] = /^[0-9a-f]{12}$/i.test(compact) ?
    compact.match(/.{2}/g) || [] : compact.split(/[:-]/);
  if (parts.length !== 6 || parts.some(part => !/^[0-9a-f]{2}$/i.test(part))) {
    throw new Error('请输入完整 MAC');
  }
  const bytes: number[] = parts.map((part: string): number => parseInt(part, 16));
  if ((bytes[0] & 1) !== 0 || bytes.every((part: number): boolean => part === 0)) throw new Error('须为非零单播 MAC');
  return bytes;
}

// RFC 1493: FDB port and bridge-port-to-ifIndex are different namespaces.
export function bridgeMacQuery(mac: string): string {
  const suffix: string = parseUnicastMac(mac).join('.');
  return '1.3.6.1.2.1.17.4.3.1.2.' + suffix + ',1.3.6.1.2.1.17.4.3.1.3.' + suffix;
}
export function bridgeIndexQuery(port: string): string {
  if (!/^[1-9]\d{0,4}$/.test(port) || Number(port) > 65535) throw new Error('桥端口须为 1–65535；0 表示未学习到端口');
  return '1.3.6.1.2.1.17.1.4.1.2.' + port;
}
export function bridgeValueLabel(oid: string, type: number, value: string): string {
  if (type !== 2 || !/^\d+$/.test(value)) return '';
  const number: number = Number(value);
  const fdb = /^1\.3\.6\.1\.2\.1\.17\.4\.3\.1\.(2|3)((?:\.\d+){6})$/.exec(oid);
  if (fdb) {
    if (fdb[2].substring(1).split('.').some((part: string): boolean => Number(part) > 255)) return '';
    if (fdb[1] === '2') return number === 0 ? '未学习到桥端口' : number <= 65535 ? '桥端口 ' + number + '（需继续映射 ifIndex，不等于面板口号）' : '桥端口值超出范围';
    const states: string[] = ['其他转发信息', '无效或已老化', '已学习并用于转发', '交换机自身地址', '管理配置的静态地址'];
    return number >= 1 && number <= 5 ? states[number - 1] : '未知 FDB 状态 ' + value;
  }
  const mapping = /^1\.3\.6\.1\.2\.1\.17\.1\.4\.1\.2\.([1-9]\d*)$/.exec(oid);
  if (mapping && Number(mapping[1]) <= 65535) return number > 0 && number <= 2147483647 ? '对应接口 ifIndex ' + number : '未提供有效 ifIndex';
  return '';
}

export function bridgePortForMapping(oid: string, type: number, value: string, truncated: boolean): string {
  if (truncated || !/^1\.3\.6\.1\.2\.1\.17\.4\.3\.1\.2(?:\.\d{1,3}){6}$/.test(oid)) return '';
  if (type !== 2 || !/^[1-9]\d{0,4}$/.test(value) || Number(value) > 65535) return '';
  return oid.split('.').slice(-6).some((part: string): boolean => Number(part) > 255) ? '' : value;
}

export function bridgeInterfaceForQuery(oid: string, type: number, value: string, truncated: boolean): string {
  const mapping = /^1\.3\.6\.1\.2\.1\.17\.1\.4\.1\.2\.([1-9]\d{0,4})$/.exec(oid);
  if (truncated || type !== 2 || !mapping || Number(mapping[1]) > 65535) return '';
  return /^[1-9]\d{0,9}$/.test(value) && Number(value) <= 2147483647 ? value : '';
}

const vlanBridgeRoots: string[] = [
  '1.3.6.1.2.1.17.7.1.4.2.1.3',
  '1.3.6.1.2.1.17.7.1.2.2.1.2',
  '1.3.6.1.2.1.17.7.1.2.2.1.3',
  '1.3.6.1.2.1.17.1.4.1.2'
];

export interface VlanBridgeRow {
  key: string;
  vlan: string;
  fdb: string;
  bridge: BridgeRow;
}

export function vlanBridgeRoot(column: number): string {
  return vlanBridgeRoots[column];
}

export function vlanBridgeInventory(rows: BridgeDatum[]): VlanBridgeRow[] {
  const mapping = new Map<string, string>();
  const tables = new Map<string, BridgeDatum[]>();
  const interfaces: BridgeDatum[] = [];
  for (const row of rows) {
    if (row.truncated) continue;
    if (row.oid.startsWith(vlanBridgeRoots[0] + '.')) {
      const suffix = row.oid.substring(vlanBridgeRoots[0].length + 1).split('.');
      if (suffix.length !== 2 || !/^\d+$/.test(suffix[0]) || !/^[1-9]\d{0,3}$/.test(suffix[1]) ||
          Number(suffix[1]) > 4094 || row.type !== 66 || !/^\d{1,10}$/.test(row.value) || Number(row.value) > 4294967295) continue;
      const previous = mapping.get(suffix[1]);
      mapping.set(suffix[1], previous !== undefined && previous !== row.value ? '' : row.value);
    } else if (row.oid.startsWith(vlanBridgeRoots[3] + '.')) {
      interfaces.push(row);
    } else {
      const column = row.oid.startsWith(vlanBridgeRoots[1] + '.') ? 1 :
        row.oid.startsWith(vlanBridgeRoots[2] + '.') ? 2 : 0;
      if (!column) continue;
      const suffix = row.oid.substring(vlanBridgeRoots[column].length + 1);
      const dot = suffix.indexOf('.');
      const fdb = suffix.substring(0, dot);
      if (!/^\d{1,10}$/.test(fdb) || Number(fdb) > 4294967295) continue;
      const table = tables.get(fdb) ?? [];
      table.push({ oid: bridgeRoots[column - 1] + suffix.substring(dot), value: row.value,
        type: row.type, truncated: false });
      tables.set(fdb, table);
    }
  }
  const result: VlanBridgeRow[] = [];
  tables.forEach((table: BridgeDatum[], fdb: string) => {
    const vlans: string[] = [];
    mapping.forEach((mapped: string, vlan: string) => { if (mapped === fdb) vlans.push(vlan); });
    vlans.sort((a: string, b: string): number => Number(a) - Number(b));
    const vlan = vlans.join(', ');
    for (const bridge of bridgeInventory(table.concat(interfaces))) {
      result.push({ key: fdb + '/' + bridge.mac, vlan: vlan, fdb: fdb, bridge: bridge });
    }
  });
  return result;
}
