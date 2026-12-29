export function rtspAddress(input: string): string {
  const value: string = input.trim();
  if (value.length > 2048) throw new Error('RTSP 地址最多 2048 个字符');
  if (/[\x00-\x20\x7f]/.test(value) || /%(?:0[0-9a-f]|1[0-9a-f]|7f)/i.test(value)) {
    throw new Error('RTSP 地址包含空白或控制字符');
  }
  if (value.includes('\\') || /%(?![0-9a-fA-F]{2})/.test(value)) throw new Error('RTSP 地址转义格式无效');
  const match = /^rtsp:\/\/([^/?#]+)([^#]*)$/i.exec(value);
  if (!match) throw new Error('请输入 rtsp://主机[:端口]/路径');
  const authority: string = match[1];
  if (authority.includes('@') || authority.includes('%')) throw new Error('请勿在地址中嵌入账号密码，交由播放器登录');
  const parts: string[] = authority.split(':');
  if (parts.length > 2 || !parts[0] || parts[0].length > 253) throw new Error('当前支持 IPv4 或主机名');
  if (parts.length === 2 && (!/^\d{1,5}$/.test(parts[1]) || Number(parts[1]) < 1 || Number(parts[1]) > 65535)) throw new Error('端口须为1–65535');
  const host = parts[0];
  if (/^[0-9.]+$/.test(host)) {
    const address: string[] = host.split('.');
    if (address.length !== 4 || address.some((p: string): boolean => !/^(0|[1-9]\d{0,2})$/.test(p) || Number(p) > 255)) throw new Error('IPv4 地址无效');
  } else if (!(host.endsWith('.') ? host.slice(0, -1) : host).split('.').every((label: string): boolean => /^[a-zA-Z0-9](?:[a-zA-Z0-9-]{0,61}[a-zA-Z0-9])?$/.test(label))) throw new Error('主机名无效');
  return 'rtsp://' + value.slice(7);
}

export function rtspPreset(input: string, hikvision: boolean, substream: boolean, channel: string = hikvision ? '1' : ''): string {
  const host = input.trim();
  if (!host || /[/?#]/.test(host)) throw new Error('请输入摄像头 IP 或主机名，可附端口');
  const authority = host.includes(':') ? host : host + ':554';
  const channelNumber = channel.trim();
  if (hikvision && !/^[1-9]\d{0,2}$/.test(channelNumber)) throw new Error('海康通道请输入 1–999 的整数');
  if (!hikvision && channelNumber && channelNumber !== '1' && channelNumber !== '2') {
    throw new Error('TP-LINK 双目镜头请输入 1 或 2，单目留空');
  }
  const path = hikvision ? '/Streaming/Channels/' + channelNumber + (substream ? '02' : '01') :
    (substream ? '/stream2' : '/stream1') + (channelNumber ? '&channel=' + channelNumber : '');
  return rtspAddress('rtsp://' + authority + path);
}
