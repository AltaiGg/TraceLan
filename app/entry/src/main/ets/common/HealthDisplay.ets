// Duration is the whole probe step, distinct from ICMP RTT.
export function healthElapsed(value: number | undefined): string {
  if (value === undefined || !Number.isInteger(value) || value < 0 || value > 1200000) return '';
  return value === 0 ? '耗时 <1 ms' : '耗时 ' + value + ' ms';
}
export function healthResponded(value: string): boolean {
  return value === '有响应' || value.startsWith('有响应 · ');
}

export function trafficCounter(value?: string): string {
  if (typeof value !== 'string' || !/^(0|[1-9][0-9]{0,19})$/.test(value) ||
    (value.length === 20 && value > '18446744073709551615')) return '未提供';
  return value;
}
