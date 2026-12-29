export function parseMacPrefixes(text: string): Map<string, string> {
  const table: Map<string, string> = new Map();
  for (const line of text.split('\n')) {
    const tab = line.indexOf('\t');
    if (tab < 0) continue;
    const prefix = line.substring(0, tab);
    const organization = line.substring(tab + 1).trim();
    if (/^(?:[0-9A-F]{6}|[0-9A-F]{7}|[0-9A-F]{9})$/.test(prefix) && organization) {
      table.set(prefix, organization);
    }
  }
  return table;
}

export function macIdentity(mac: string, vendors: Map<string, string>): string {
  if (!/^([0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}$/.test(mac)) return 'MAC 格式无效';
  const normalized: string = mac.replace(/:/g, '').toUpperCase();
  const first: number = parseInt(normalized.substring(0, 2), 16);
  if (normalized === '000000000000') return '未指定地址';
  if (normalized === 'FFFFFFFFFFFF') return '广播地址';
  if ((first & 1) !== 0) return '组播地址';
  if ((first & 2) !== 0) return '本地管理地址（可能随机化），不推断厂商';
  const vendor = vendors.get(normalized.substring(0, 9)) ??
    vendors.get(normalized.substring(0, 7)) ?? vendors.get(normalized.substring(0, 6));
  return vendor ? 'MAC 前缀登记组织：' + vendor + '（不代表设备型号）' : '全球分配地址，当前表未匹配厂商';
}
