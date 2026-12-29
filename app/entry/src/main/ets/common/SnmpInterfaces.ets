// IF-MIB column and enum definitions: https://www.rfc-editor.org/rfc/rfc2863.html
export interface InterfaceDatum { oid: string; value: string; type: number; truncated: boolean; }
export interface InterfaceStatus {
  index: number; name: string; description: string; admin: string; oper: string;
  speed: string; received: string; sent: string; inputErrors: string; outputErrors: string;
}

export function interfaceQuery(index: string, errors: boolean = false, highCapacity: boolean = false): string {
  if (!/^[1-9]\d{0,9}$/.test(index) || Number(index) > 2147483647) throw new Error('接口索引须为 1–2147483647');
  return ['1.3.6.1.2.1.2.2.1.2', '1.3.6.1.2.1.2.2.1.7', '1.3.6.1.2.1.2.2.1.8',
    '1.3.6.1.2.1.2.2.1.5', errors ? '1.3.6.1.2.1.2.2.1.14' : highCapacity ? '1.3.6.1.2.1.31.1.1.1.6' : '1.3.6.1.2.1.2.2.1.10',
    errors ? '1.3.6.1.2.1.2.2.1.20' : highCapacity ? '1.3.6.1.2.1.31.1.1.1.10' : '1.3.6.1.2.1.2.2.1.16',
    '1.3.6.1.2.1.31.1.1.1.1', '1.3.6.1.2.1.31.1.1.1.15'].map((oid: string): string => oid + '.' + index).join(',');
}

const interfaceWalkRoots: string[] = [
  '1.3.6.1.2.1.2.2.1.8', '1.3.6.1.2.1.31.1.1.1.1', '1.3.6.1.2.1.31.1.1.1.15',
  '1.3.6.1.2.1.2.2.1.14', '1.3.6.1.2.1.2.2.1.20',
];

export function interfaceWalkRoot(metric: number): string {
  if (!Number.isInteger(metric) || metric < 0 || metric >= interfaceWalkRoots.length) throw new Error('请选择接口指标');
  return interfaceWalkRoots[metric];
}

export function interfaceStatuses(values: InterfaceDatum[]): InterfaceStatus[] {
  const output: InterfaceStatus[] = [];
  for (const value of values) {
    const basic = /^1\.3\.6\.1\.2\.1\.2\.2\.1\.(2|5|7|8|10|14|16|20)\.([1-9]\d*)$/.exec(value.oid);
    const extended = /^1\.3\.6\.1\.2\.1\.31\.1\.1\.1\.(1|6|10|15)\.([1-9]\d*)$/.exec(value.oid);
    const match = basic || extended;
    if (!match || Number(match[2]) > 2147483647) continue;
    const index: number = Number(match[2]);
    let row = output.find((item: InterfaceStatus): boolean => item.index === index);
    if (!row) {
      row = { index: index, name: '未读取', description: '未读取', admin: '未读取', oper: '未读取', speed: '未读取', received: '未读取', sent: '未读取', inputErrors: '未读取', outputErrors: '未读取' };
      output.push(row);
    }
    if (value.truncated) continue;
    const column: number = Number(match[1]);
    if (value.type === 4 && ((basic && column === 2) || (extended && column === 1))) {
      if (basic) row.description = value.value; else row.name = value.value;
      continue;
    }
    if (!/^\d+$/.test(value.value)) continue;
    if (extended && value.type === 70 && (column === 6 || column === 10) &&
      /^(0|[1-9][0-9]{0,19})$/.test(value.value) &&
      (value.value.length < 20 || value.value <= '18446744073709551615')) {
      const counter = value.value + ' 字节（Counter64）';
      if (column === 6) row.received = counter; else row.sent = counter;
      continue;
    }
    const number: number = Number(value.value);
    if (basic && value.type === 2 && (column === 7 || column === 8)) {
      const states: string[] = column === 7 ? ['启用', '禁用', '测试中'] : ['运行', '关闭', '测试中', '未知', '休眠', '接口不存在', '下层接口关闭'];
      const label: string = number >= 1 && number <= states.length ? states[number - 1] : '未知枚举 ' + value.value;
      if (column === 7) row.admin = label; else row.oper = label;
    }
    if (value.type === 66 && number <= 4294967295 && column === (basic ? 5 : 15)) {
      if (extended) row.speed = value.value + ' Mbit/s（ifHighSpeed）';
      else if (!row.speed.includes('ifHighSpeed')) row.speed = number === 4294967295 ? '超出 ifSpeed 范围，需读取 ifHighSpeed' : value.value + ' bit/s';
    }
    if (basic && value.type === 65 && number <= 4294967295) {
      if (column === 10 && !row.received.includes('Counter64')) row.received = value.value + ' 字节（Counter32）';
      if (column === 14) row.inputErrors = value.value + ' 包（Counter32）';
      if (column === 20) row.outputErrors = value.value + ' 包（Counter32）';
      if (column === 16 && !row.sent.includes('Counter64')) row.sent = value.value + ' 字节（Counter32）';
    }
  }
  return output.sort((a: InterfaceStatus, b: InterfaceStatus): number => a.index - b.index);
}
