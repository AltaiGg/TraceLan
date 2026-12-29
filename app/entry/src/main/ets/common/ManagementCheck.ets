export interface ManagementStart { op: string; ip: string; ports: number[]; full?: boolean; }
export interface ManagementPage {
  base?: number; static?: boolean; dns_server?: string; note?: string;
  task: number; state: number; done: number; total: number; error: number; ms: number;
  target: string; local: string; mask: string; gw: string; index: number; kind: number;
  port: number; status: number; code: number; elapsed: number;
}
function integer(value: number, low: number, high: number): boolean { return Number.isInteger(value) && value >= low && value <= high; }
function ip(value: string): string {
  if (typeof value !== 'string' || !/^\d{1,3}(\.\d{1,3}){3}$/.test(value)) throw new Error('请输入正确的 IPv4 地址');
  const parts: number[] = value.split('.').map((part: string): number => Number(part));
  if (parts.some((part: number): boolean => part > 255)) throw new Error('IPv4 地址超出范围');
  return parts.join('.');
}
export function managementStart(address: string, ports: string, full: boolean = false): ManagementStart {
  const target: string = full && !address.trim() ? '0.0.0.0' : ip(address.trim()); const first: number = Number(target.split('.')[0]);
  if ((first === 0 && !(full && target === '0.0.0.0')) || first === 127 || first >= 224) throw new Error('目标须为可用的单播 IPv4 地址');
  const tokens: string[] = ports.trim() ? ports.trim().split(/[,，\s]+/) : [];
  if (tokens.length > 8 || tokens.some((part: string): boolean => !/^\d{1,5}$/.test(part))) throw new Error('最多填写 8 个端口，以逗号分隔');
  const numbers: number[] = tokens.map((part: string): number => Number(part));
  if (numbers.some((port: number): boolean => !integer(port, 1, 65535))) throw new Error('端口范围为 1–65535');
  for (let i: number = 0; i < numbers.length; i++) if (numbers.indexOf(numbers[i]) !== i) throw new Error('端口不能重复');
  if (full && target === '0.0.0.0' && numbers.length) throw new Error('未指定管理目标时不能填写端口');
  return full ? { op: 'start', ip: target, ports: numbers, full: true } : { op: 'start', ip: target, ports: numbers };
}
export function managementPage(text: string, task: number, index: number): ManagementPage {
  const value: ManagementPage = JSON.parse(text) as ManagementPage;
  const base: number = value?.base === undefined ? 0 : value.base;
  if (!value || (base !== 0 && base !== 5) || !integer(value.task, 1, 4294967295) || (task !== -1 && value.task !== task) || value.index !== index ||
    !integer(value.total, base + 1, base + 9) || !integer(value.done, 0, value.total) || !integer(value.state, 1, 4) ||
    !integer(value.ms, 0, 1200000) || !integer(value.error, 0, 4294967295) || index >= value.total ||
    value.kind !== (index < base ? index + 3 : index === base ? 1 : 2) || !integer(value.port, index > base ? 1 : 0, index > base ? 65535 : 0) ||
    !integer(value.status, 0, base ? 6 : 5) || !integer(value.code, 0, 4294967295) || !integer(value.elapsed, -1, 1200000) ||
    ((value.status === 0 || value.status === 6) ? value.elapsed !== -1 : value.elapsed < 0)) throw new Error('体检结果或任务关联无效');
  ip(value.target); ip(value.local); ip(value.mask); ip(value.gw);
  if (base && (typeof value.static !== 'boolean' || typeof value.dns_server !== 'string')) throw new Error('体检配置来源缺失');
  if (base) ip(value.dns_server as string);
  if (value.note !== undefined && (typeof value.note !== 'string' || value.note.length > 64)) throw new Error('体检结果说明无效');
  if (value.kind !== 2 && (value.status === 2 || value.status === 5)) throw new Error('非TCP检测状态无效');
  return value;
}
export function managementLabel(row: ManagementPage): string {
  const name: string = row.kind === 1 ? '管理设备 Ping' : row.kind === 2 ? 'TCP ' + row.port : row.kind === 3 ? '网口链路' : row.kind === 4 ? '地址配置' : row.kind === 5 ? '默认网关 Ping' : row.kind === 6 ? 'DNS 解析' : '外网 Ping';
  let result: string = row.status === 0 ? '未检测' : row.status === 1 ? (row.kind === 2 ? '连接成功' : row.kind === 3 ? '链路已就绪' : row.kind === 4 ? (row.static ? '静态地址已配置' : '自动地址已配置') : row.kind === 6 ? '解析成功' : '收到回应') :
    row.status === 2 ? '目标拒绝连接' : row.status === 3 ? '超时未响应' : row.status === 5 ? '目标重置连接' : row.status === 6 ? '跳过：缺少前置网络条件' : row.kind === 3 ? '网口链路未就绪' : row.kind === 4 ? '尚无可用 IPv4 地址' : '检测错误 ' + row.code;
  if (row.status !== 0) {
    if (row.note === 'dns_tcp_required') result = '结果不充分：DNS 需要 TCP 重试';
    else if (row.note === 'dns_no_ipv4') result = '未得到该域名的 IPv4 地址';
    else if (row.note === 'dns_unconfigured') result = '跳过：未配置 DNS 服务器';
    else if (row.note === 'gateway_unconfigured') result = '跳过：未配置默认网关';
    else if (row.note === 'no_management_target') result = '跳过：未指定管理目标';
  }
  return name + '：' + result + (row.elapsed >= 0 ? ' · ' + (row.elapsed === 0 ? '<1' : row.elapsed.toString()) + ' ms' : '');
}
export function managementFailure(status: number): string {
  if (status === 1) return '目标或端口参数无效，请检查输入';
  if (status === 2) return '当前固件不支持管理目标体检，请更新探针';
  if (status === 3) return '探针正忙，请等待当前任务结束';
  if (status === 4) return '蓝牙会话无效，请重新连接';
  if (status === 5) return '探针未能完成请求，请重连后重试';
  if (status === 6) return '当前连接无法访问该任务，请重新连接并开始检测';
  return '探针返回未知结果，执行状态未确认';
}
// Suggestions are explicitly hypotheses, never a diagnosis from one timeout.
export function managementInference(rows: ManagementPage[]): string {
  if (!rows.length) return '尚无本轮检测结果。';
  if (rows.some((row: ManagementPage) => row.status === 0)) return '结果尚不完整，只保留已取得的事实，暂不作整体判断。';
  const link = rows.find((row: ManagementPage) => row.kind === 3);
  const address = rows.find((row: ManagementPage) => row.kind === 4);
  const gateway = rows.find((row: ManagementPage) => row.kind === 5);
  const dns = rows.find((row: ManagementPage) => row.kind === 6);
  const wan = rows.find((row: ManagementPage) => row.kind === 7);
  const target = rows.find((row: ManagementPage) => row.kind === 1);
  const ports = rows.filter((row: ManagementPage) => row.kind === 2);
  if (link?.status === 4) return '先检查网线和上联端口。链路未就绪，跳过的项目不能用于判断上游服务状态。';
  if (address?.status === 4) return address.static ? '静态地址尚不可用，建议核对地址配置和链路；尚未定位具体原因。' : '尚无可用自动地址，可能与 DHCP 服务或接入口配置有关；尚未定位具体原因。';
  const hints: string[] = [];
  if (gateway?.status === 3 && wan?.status === 1) hints.push('外网目标能回应，网关可能禁用 ICMP；网关未回应 Ping 不等于不可达。');
  if (dns?.note === 'dns_tcp_required') hints.push('DNS 需要 TCP 重试，本轮未完成解析，不能直接判定 DNS 故障。');
  else if (dns?.note === 'dns_unconfigured') hints.push('未配置 DNS，已跳过解析；其他项目成功不代表域名访问正常。');
  else if (dns && (dns.status === 3 || dns.status === 4) && wan?.status === 1) hints.push('外网 IP 能回应而解析未成功，建议检查 DNS 配置、服务或查询策略。');
  if (gateway?.status === 1 && wan?.status === 3) hints.push('网关可回应而外网目标未回应，可能涉及上游路由或 ICMP 策略，尚不能确定断网。');
  if (target?.status === 3 && ports.some((row: ManagementPage) => row.status === 1 || row.status === 2 || row.status === 5)) hints.push('管理目标有 TCP 回应，Ping 未回应可能与 ICMP 策略有关，不能判定设备离线。');
  if (ports.some((row: ManagementPage) => row.status === 1)) hints.push('至少一个管理端口可连接，但这不证明登录或业务服务正常。');
  else if (target?.status === 1 && ports.length && ports.every((row: ManagementPage) => row.status === 2 || row.status === 5)) hints.push('设备可响应，所选端口未建立连接，建议核对管理端口和服务状态。');
  if (hints.length) return hints.slice(0, 4).join('\n');
  if (rows.every((row: ManagementPage) => row.status === 6)) return '本轮项目均已跳过，暂无成功检测证据。';
  return rows.every((row: ManagementPage) => row.status === 1 || row.status === 6) ? '已测项目均有成功结果；跳过或未选择的项目不在结论范围内。' : '未取得充分的整体结论，请结合逐项结果核对地址与访问策略；超时不能单独证明离线。';
}
