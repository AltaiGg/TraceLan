import { pasteboard } from '@kit.BasicServicesKit';
import { saveCredential, readCredential, removeCredential } from '../common/CredentialVault';
import { ManagementPage, managementStart, managementPage, managementLabel, managementFailure, managementInference } from '../common/ManagementCheck';
import { healthElapsed, healthResponded, trafficCounter } from '../common/HealthDisplay';
import { ProbeTransport } from '../common/ProbeTransport';
import { rtspAddress, rtspPreset } from '../common/RtspAddress';
import { parseUnicastMac, bridgeMacQuery, bridgeIndexQuery, bridgeValueLabel, bridgePortForMapping, bridgeInterfaceForQuery, bridgeWalkRoot, bridgeInventory, BridgeRow, vlanBridgeRoot, vlanBridgeInventory, VlanBridgeRow } from '../common/BridgeMib';
import { macIdentity, parseMacPrefixes } from '../common/MacIdentity';
import { InterfaceDatum, InterfaceStatus, interfaceQuery, interfaceStatuses, interfaceWalkRoot } from '../common/SnmpInterfaces';
import { picker, fileIo } from '@kit.CoreFileKit';
import { ble, constant } from '@kit.ConnectivityKit';
import { util } from '@kit.ArkTS';
import { BoardAccess, boardAccessRows, snapshotHosts, HostIdentity, ipv4Text, subnetInfo, compareSnapshots, previousCompleteScan, defaultScanRange, validateScanRange } from '../common/NetworkMath';
import { NetworkSnapshot, DeviceRecord, DeviceCheck, ProbeStore } from '../common/ProbeStore';
import { common, abilityAccessCtrl } from '@kit.AbilityKit';

interface MtuPage { task: number; state: number; error: number; passed: number; failed: number; inconclusive: boolean; capped: boolean; inconsistent: boolean; probes: number; last_size: number; last_kind: number; last_code: number; advertised_mtu: number; }
interface QueuedTrace { job: number; state: number; position?: number; wait?: string; reason: number; result?: TracePage; }
interface TracePage { task: number; state: number; count: number; error: number; reached: boolean; limited: boolean; source?: string; hop?: number; kind?: number; code?: number; ms?: number; }
interface DhcpPage { revision?: number; index?: number; task: number; state: number; count: number; error: number; limited: boolean; server?: string; source_mac?: string; offered?: string; mask?: string; gateway?: string; dns?: string; lease_seconds?: number; }
interface LldpPage { next?: number; source_truncated?: boolean; protocol?: string; management_ipv4?: string; management_ipv6?: string; capabilities?: number; enabled_capabilities?: number; listening?: boolean; listen_error?: number; generation: number; count: number; evicted: number; field?: number; value?: string; source?: string; age_ms?: number; remaining_ms?: number; truncated?: boolean; error?: number; }
interface LldpRow { protocol: string; management: string; managementV6: string; capabilities: number; enabled: number; source: string; fields: string[]; age: number; remaining: number; truncated: boolean; }
interface PendingScan { generation: number; created: number; hosts: string; start: string; end: string; }
interface ResultSource { tool: string; target: string; network: string; started: string; accessGeneration?: number; }
interface BatchRow { ip: string; ms: number; }
interface BatchPage { task: number; state: number; error: number; done: number; total: number; count: number; next: number; limited: boolean; ms: number; rows: BatchRow[]; }
interface MdnsPage { task: number; state: number; error: number; count: number; limited: boolean; ms: number; field?: number; value?: string; port?: number; truncated?: boolean; next: number; part: number; }
interface MdnsRow { instance: string; hostname: string; service: string; addresses: string; txt: string; port: number; truncated: boolean; }
interface SsdpPage { task: number; state: number; error: number; count: number; limited: boolean; ms: number; ip?: string; field?: number; value?: string; truncated?: boolean; next: number; part: number; }
interface SsdpRow { ip: string; server: string; location: string; usn: string; service: string; truncated: boolean; }
interface IdentifyHttp { title?: string; server?: string; }
interface IdentifyEvidence { mac?: string; open_ports?: number[]; http?: IdentifyHttp; sys_descr?: string; }
interface IdentifyReply { ip: string; evidence: IdentifyEvidence; details_limited?: boolean; }
interface SnoopingRead { ip: string; statusOid: string; counterOid: string; origin: string; generation: number; time: string; }
interface SnmpPage { target?: string; network_changed?: boolean; task: number; state: number; error: number; agent_error: number; count: number; limited: boolean; ms: number; oid?: string; value?: string; type?: number; hex?: boolean; truncated?: boolean; next: number; part: number; }
interface SnmpRow { oid: string; value: string; type: number; hex: boolean; truncated: boolean; }
interface ConfigStatus { storage_error?: number; interface_error?: number; rollback?: number; rollback_error?: number; task: number; state: number; error: number; static: boolean; conflict: string; }
interface QueuedHealth { job: number; state: number; reason: number; position?: number; wait?: string; result?: ManagementPage; }
interface NetInfo { guard_ip?: boolean; link_generation?: number; neighbors?: boolean; dhcp_probe?: boolean; set_ip?: boolean; lease_pending?: boolean; ip?: string; mask?: string; gw?: string; queued_health?: boolean; queued_tcp?: boolean; queued_arp?: boolean; queued_trace?: boolean; queued_mtu?: boolean; system_control?: boolean; rx_packets?: string; tx_packets?: string; rx_bytes?: string; tx_bytes?: string; rx_errors?: string; tx_errors?: string; static?: boolean | null; mac: string; dns: string; dhcp_server: string; lease_seconds: number; speed: number; full_duplex: number; up: boolean; uptime: number; }
interface ProbeStatus {
  ip: string;
  mask: string;
  gw: string;
  link: boolean;
  ping?: number;
  dns?: number;
  wan?: number;
  age?: number;
  ge?: number;
  de?: number;
  we?: number;
  gm?: number;
  wm?: number;
  gl?: number;
  wl?: number;
}

interface NetworkToolStatus { task: number; kind: number; state: number; error: number; ms: number; value?: string; timestamp?: number; stratum?: number; }
interface HttpStatus { target?: string; port?: number; tls?: boolean; details_limited?: boolean; task: number; state: number; status: number; error: number; ms: number; truncated: boolean; server?: string; title?: string; location?: string; }
interface TerminalStatus { fingerprint?: string; session: number; state: number; error: number; next: number; end: number; lost: boolean; hex: string; }
interface QueuedMtu { job: number; state: number; reason: number; position?: number; wait?: string; result?: MtuPage; }
interface QueuedPing { job: number; state: number; reason: number; position?: number; wait?: string; result?: PingStatus; }
interface PingStatus { task: number; state: number; total: number; sent: number; received: number; loss: number; min: number; avg: number; max: number; ms: number; error: number; }
interface HotspotStatus { configurable?: boolean; control?: boolean; on: boolean; busy: boolean; clients: number; clients_known?: boolean; error: number; ssid: string; ip: string; }
interface PortRow { port: number; status: number; error: number; }
interface QueuedTcp { job: number; state: number; reason: number; position?: number; wait?: string; result?: PortPage; }
interface PortPage { network_changed?: boolean; task: number; state: number; done: number; total: number; next: number; ms: number; rows: PortRow[]; }
interface ScanRow { ip: string; mac: string; }
interface QueuedArp { job: number; state: number; reason: number; position?: number; wait?: string; result?: ScanPage; }
interface ScanPage { network_changed?: boolean; error?: number; task: number; state: number; done: number; total: number; count: number; next: number; ms: number; rows: ScanRow[]; }
const SERVICE_UUID: string = '01000000-7645-5350-3332-2d50524f4253';
const CHARACTERISTIC_UUID: string = '02000000-7645-5350-3332-2d50524f4253';

@Entry
@Component
struct Index {
  @State lldpNetwork: string = '';
  @State lldpReadAt: string = '未读取';
  @State rtspInput: string = '';
  @State rtspHost: string = '';
  @State rtspHikvisionChannel: string = '1';
  @State rtspTpChannel: string = '';
  @State rtspMessage: string = '';
  @State rtspOpening: boolean = false;
  @State mtuTarget: string = '223.5.5.5';
  @State mtuActive: boolean = false;
  @State mtuMessage: string = '尚未测量';
  @State mtuSummary: string = '';
  @State mtuOrigin: string = '';
  @State mtuGeneration: number = -1;
  @State queuedMtuSupported: boolean = false;
  private mtuJob: number = 0;
  private mtuStopPending: boolean = false;
  private mtuTimer: number = -1;
  private mtuTask: number = -1;
  @State traceTarget: string = '223.5.5.5';
  @State traceHops: string = '16';
  @State queuedTraceSupported: boolean = false;
  private traceJob: number = 0;
  private traceStopPending: boolean = false;
  @State traceActive: boolean = false;
  @State traceRows: TracePage[] = [];
  @State traceMessage: string = '尚未探测';
  @State traceOrigin: string = '';
  @State traceGeneration: number = -1;
  private traceTimer: number = -1;
  private traceTask: number = -1;
  @State dhcpGeneration: number = -1;
  @State dhcpOrigin: string = '尚无任务';
  @State dhcpActive: boolean = false;
  @State dhcpRows: DhcpPage[] = [];
  @State dhcpMessage: string = '尚未探测';
  @State snoopingIp: string = '';
  @State snoopingStatusOid: string = '';
  @State snoopingCounterOid: string = '';
  @State snoopingResult: string = '';
  private activeSnooping?: SnoopingRead;
  @State dhcpSwitchNote: string = '';
  private dhcpTimer: number = -1;
  private dhcpTask: number = -1;
  private dhcpUnified: boolean = false;
  private dhcpSupported: boolean = false;
  private dhcpIo: boolean = false;
  private dhcpStopPending: boolean = false;
  @State lldpRows: LldpRow[] = [];
  @State lldpListening: boolean = false;
  @State lldpBusy: boolean = false;
  @State lldpMessage: string = '尚未读取';
  @State selectedPage: number = 0;
  @State managementIp: string = '';
  @State queuedHealthSupported: boolean = false;
  private healthJob: number = 0;
  private managementDeviceId: number = 0;
  @State managementFull: boolean = true;
  private managementBase: number = 0;
  private managementDns: string = '';
  private managementStatic: boolean = false;
  @State managementPorts: string = '80,443';
  @State managementActive: boolean = false;
  @State managementMessage: string = '尚未检测';
  @State managementRows: ManagementPage[] = [];
  @State managementOrigin: string = '';
  private managementTimer: number = -1;
  private managementTask: number = -1;
  private managementTotal: number = 0;
  private managementSubmittedIp: string = '';
  private managementSubmittedPorts: number[] = [];
  private managementNetwork: string = '';
  private managementStopRequested: boolean = false;
  private managementFinalRefreshes: number = 0;
  private managementGeneration: number = 0;
  private managementReading: boolean = false;
  @State showToolMenu: boolean = true;
  @State toolSearch: string = '';
  @State scanSearch: string = '';
  @State bluetoothConnected: boolean = false;
  @State showScanMenu: boolean = true;
  @State selectedTool: number = 0;
  @State selectedScan: number = 0;
  private pageScrollers: Scroller[] = [new Scroller(), new Scroller(), new Scroller(), new Scroller(), new Scroller()];
  private toolDescriptions: string[] = ['连通性、延迟与丢包', '检查开放的 TCP 端口', '远程登录设备终端', '网页响应与证书检测', '读取设备管理信息', '主机名、唤醒与时间', '设置探针网口地址', '计算地址范围与掩码', '逐跳查看网络路径', '检测路径报文大小', '交给手机播放器打开', '链路到管理端口的完整检查'];
  private scanDescriptions: string[] = ['发现同网段 IP 与 MAC', '批量检测地址是否响应', '发现 UPnP 设备与服务', '发现本地服务与主机', '读取上联设备与端口', '查找 DHCP 服务器'];
  private toolNames: string[] = ['Ping', '端口体检', 'SSH / Telnet', 'HTTP / HTTPS', 'SNMP', '反查 / WOL / NTP', '静态 IP / DHCP', '子网计算器', 'Traceroute', 'MTU 探测', '摄像头 RTSP', '一键网络体检'];
  private scanNames: string[] = ['ARP 设备扫描', '批量 Ping', 'SSDP / UPnP', 'mDNS / DNS-SD', 'LLDP / CDP 邻居', 'DHCP 服务器'];
  @State phase: string = '未连接';
  @State ip: string = '—';
  @State subnetMask: string = '—';
  @State gateway: string = '—';
  @State link: string = '—';
  @State raw: string = '';
  @State dnsAddress: string = '—';
  @State netDetails: string = '';
  @State addressSummary: string = '等待探针确认地址模式';
  @State ouiVersion: string = 'OUI 数据加载中';
  @State trafficDetails: string = '连接后读取探针侧计数';
  @State resultSources: ResultSource[] = [];
  private ethernetGeneration: number = -1;
  @State accessGeneration: number = 0;
  @State exportBusy: boolean = false;
  @State exportMessage: string = '';
  @State storageMessage: string = '本地记录初始化中';
  @State boardRows: BoardAccess[] = [];
  @State boardMessage: string = '';
  @State boardBusy: boolean = false;
  private boardTransportReady: boolean = false;
  @State historyQuery: string = '';
  @State accessHistoryOnly: boolean = false;
  @State completeHistoryOnly: boolean = false;
  @State visibleHistory: NetworkSnapshot[] = [];
  @State historyLimit: number = 20;
  @State historyPane: number = 0;
  @State savedHosts: HostIdentity[] = [];
  @State savedHostNotice: string = '';
  @State savedHostLimit: number = 10;
  @State savedHostQuery: string = '';
  @State expandedHistory: number = -1;
  @State comparisonRecord: number = -1;
  private comparisonBaseline: number = -1;
  @State snapshotEditor: boolean = false;
  @State savingDevice: boolean = false;
  @State editingDeviceId: number = 0;
  @State deviceEditor: boolean = false;
  @State identifyText: string = '';
  @State identifyTarget: string = '';
  @State identifyAccess: number = -1;

  @State evidenceExpanded: boolean = false;
  @State devicesLoading: boolean = false;
  private requestedFavorites?: boolean;
  private requestedDeviceLimit?: number;
  private deviceRequest: number = 0;
  @State deviceLimit: number = 25;
  @State favoritesOnly: boolean = false;
  @State historyRows: NetworkSnapshot[] = [];
  @State deviceRows: DeviceRecord[] = [];
  @State snapshotNote: string = '';
  @State snapshotDiff: string = '';
  @State deviceIp: string = '';
  @State devicePort: string = '80';
  @State deviceName: string = '';
  @State deviceNote: string = '';
  @State calculatorIp: string = '';
  @State calculatorMask: string = '255.255.255.0';
  @State calculatorResult: string = '';
  private pendingScans: PendingScan[] = [];
  @State historyBusy: boolean = false;
  private leaseReadPending: boolean = false;
  private connectionRecorded: boolean = false;
  private recordedDns: string = "";
  private networkIdentity: string = '';
  private scanSourceStart: string = '';
  private scanSourceEnd: string = '';
  private scanGenerationAtStart: number = -1;
  private scanSourceNetwork: string = '';
  private scanComplete: boolean = false;
  private localStore: ProbeStore = new ProbeStore();
  @State gatewayTest: string = '待检测';
  @State gatewayElapsed: string = '';
  @State dnsElapsed: string = '';
  @State internetElapsed: string = '';
  @State dnsTest: string = '待检测';
  @State internetTest: string = '待检测';
  @State notice: string = '请连接探针';
  @State updated: string = '—';
  @State scanStart: string = '';
  @State scanEnd: string = '';
  @State automaticScanRange: string[] = ['', ''];
  @State scanMessage: string = '尚未扫描';
  @State scanRows: ScanRow[] = [];
  @State queuedArpSupported: boolean = false;
  private arpJob: number = 0;
  private arpStopPending: boolean = false;
  @State scanActive: boolean = false;
  @State portTarget: string = '';
  @State portInput: string = '22,23,80,443,445,3389,8080,8443';
  @State portRows: PortRow[] = [];
  @State portMessage: string = '尚未扫描';
  @State queuedTcpSupported: boolean = false;
  private tcpJob: number = 0;
  private tcpStopPending: boolean = false;
  @State portActive: boolean = false;
  @State hotspotOn: boolean = false;
  @State hotspotBusy: boolean = false;
  @State hotspotMessage: string = '连接后读取热点状态';
  @State hotspotSsid: string = '';
  @State systemControl: boolean = false;
  @State systemMessage: string = '';
  @State systemBusy: boolean = false;
  @State hotspotConfigurable: boolean = false;
  @State hotspotNameInput: string = '';
  @State hotspotPasswordInput: string = '';
  @State hotspotConfigMessage: string = '';
  @State hotspotIp: string = '';
  private unifiedHotspotControl: boolean = false;
  private eventClient?: ble.GattClientDevice;
  private eventHandler?: (value: ble.BLECharacteristic) => void;
  @State pingTarget: string = '';
  @State pingCount: string = '10';
  private pingStopPending: boolean = false;
  private pingJob: number = 0;
  @State pingActive: boolean = false;
  @State pingMessage: string = '尚未检测';
  @State pingStats: string = '';
  @State terminalSsh: boolean = true;
  @State sshFingerprint: string = '';
  @State sshAwaitingApproval: boolean = false;
  @State credentialBusy: boolean = false;
  @State sshVaultMessage: string = '';
  @State snmpVaultMessage: string = '';
  @State sshUser: string = '';
  @State sshPassword: string = '';
  @State terminalTarget: string = '';
  @State terminalPort: string = '22';
  @State terminalInput: string = '';
  @State terminalHidden: boolean = true;
  @State terminalActive: boolean = false;
  @State terminalConnected: boolean = false;
  @State terminalMessage: string = '尚未连接';
  @State terminalOutput: string = '';
  private terminalRaw: string = '';
  @State httpTarget: string = '';
  @State httpPort: string = '80';
  @State httpTls: boolean = false;
  @State httpPath: string = '/';
  @State httpActive: boolean = false;
  private httpActiveTls: boolean = false;
  private httpActiveTarget: string = '';
  private httpActivePort: number = 0;
  @State httpMessage: string = '尚未探测';
  @State httpResult: string = '';
  @State httpIdentityText: string = '';
  @State networkToolIp: string = '';
  @State wolMac: string = '';
  @State networkToolActive: boolean = false;
  @State networkToolMessage: string = '尚未执行';
  @State networkToolResult: string = '';
  @State staticIp: string = '';
  @State staticMask: string = '';
  @State staticGateway: string = '';
  @State staticDns: string = '';
  @State configActive: boolean = false;
  @State configChecking: boolean = false;
  private controlIo: boolean = false;
  private configIo: boolean = false;
  private followDhcp: boolean = false;
  @State configMessage: string = '尚未修改网络配置';
  @State bridgePort: string = '';
  private interfaceBatchSecret: number[] = [];
  private interfaceBatchNext: number = 0;
  private interfaceBatchClient?: ble.GattClientDevice;
  private interfaceBatchTarget: string = '';
  private interfaceBatchLimited: boolean = false;
  private bridgeBatch: boolean = false;
  private vlanBridgeBatch: boolean = false;
  @State vlanBridgeRows: VlanBridgeRow[] = [];
  @State bridgeRows: BridgeRow[] = [];
  private interfaceWalkTimes: Map<string, string> = new Map();
  private interfaceWalkHistory: Map<string, InterfaceDatum[]> = new Map();
  private interfaceGeneration: number = -1;
  private interfaceWalkScope: string = '';
  private activeWalkRoot: string = '';
  @State interfaceWalkSummary: string = '';
  @State interfaceWalkMetric: number = 0;
  @State interfaceIndex: string = '1';
  @State interfaceRows: InterfaceStatus[] = [];
  @State snmpTarget: string = '';
  @State snmpCommunity: string = '';
  @State snmpOids: string = '1.3.6.1.2.1.1.1.0,1.3.6.1.2.1.1.5.0';
  private snmpStopPending: boolean = false;
  @State snmpActive: boolean = false;
  private snmpActiveTarget: string = '';
  private snmpIo: boolean = false;
  @State snmpMessage: string = '尚未查询';
  @State snmpRows: SnmpRow[] = [];
  @State ssdpActive: boolean = false;
  @State ssdpMessage: string = '尚未发现';
  @State ssdpRows: SsdpRow[] = [];
  @State mdnsFilter: string = '';
  @State mdnsActive: boolean = false;
  @State mdnsMessage: string = '尚未发现';
  @State mdnsRows: MdnsRow[] = [];
  @State batchStart: string = '';
  @State batchEnd: string = '';
  @State batchActive: boolean = false;
  @State batchMessage: string = '尚未探测';
  @State batchRows: BatchRow[] = [];
  private batchTimer: number = -1;
  private batchStopPending: boolean = false;
  private batchCursor: number = 0;
  private batchTask: number = -1;
  private mdnsTimer: number = -1;
  private mdnsStopPending: boolean = false;
  private mdnsCursor: number = 0;
  private mdnsPart: number = 0;
  private mdnsTask: number = -1;
  private mdnsCurrent: MdnsRow = { instance: '', hostname: '', service: '', addresses: '', txt: '', port: 0, truncated: false };
  private ssdpTimer: number = -1;
  private ssdpStopPending: boolean = false;
  private ssdpCursor: number = 0;
  private ssdpPart: number = 0;
  private ssdpTask: number = -1;
  private ssdpCurrent: SsdpRow = { ip: '', server: '', location: '', usn: '', service: '', truncated: false };
  private snmpTimer: number = -1;
  private snmpCursor: number = 0;
  private snmpPart: number = 0;
  private snmpTask: number = -1;
  private snmpPendingRow?: SnmpRow;
  private configTimer: number = -1;
  private configCancelPending: boolean = false;
  private guardIp: boolean = false;
  private setIpSupported: boolean = false;
  private configDhcp: boolean = false;
  private configUnified: boolean = false;
  private configTask: number = -1;
  private networkToolTimer: number = -1;
  private networkToolStopPending: boolean = false;
  private networkToolIo: boolean = false;
  private networkToolTask: number = -1;
  private networkToolKind: number = 0;
  private httpTimer: number = -1;
  private httpStopPending: boolean = false;
  private httpTask: number = -1;
  private terminalTimer: number = -1;
  private terminalClosePending: boolean = false;
  private terminalCursor: number = 0;
  private terminalSession: number = -1;
  private pingTimer: number = -1;
  private pingTask: number = -1;
  private portTimer: number = -1;
  private portCursor: number = 0;
  private portTask: number = -1;
  private scanTimer: number = -1;
  private scanCursor: number = 0;
  private scanTask: number = -1;
  private refreshTimer: number = -1;
  private reconnectTimer: number = -1;
  private reconnectAttempts: number = 0;
  private reconnectAllowed: boolean = true;
  private reading: boolean = false;
  private statusReadClient?: ble.GattClientDevice;
  private statusReadStarted: number = 0;
  private unifiedTransport: ProbeTransport = new ProbeTransport();
  private lastRead: number = 0;
  private client?: ble.GattClientDevice;
  private scanning: boolean = false;
  private deviceId: string = '';
  @State lastProbeId: string = '';
  private preferredProbeId: string = '';
  private scanTimeout: number = -1;
  private scanGeneration: number = 0;
  private ouiVendors: Map<string, string> = new Map();
  private seenDevices: Map<string, string> = new Map();

  private onFound = (devices: Array<ble.ScanResult>): void => {
    for (let device of devices) {
      let advertisedName: string = device.deviceName;
      const adv = new Uint8Array(device.data);
      for (let i: number = 0; i + 1 < adv.length;) {
        const length: number = adv[i];
        if (length === 0 || i + length >= adv.length) break;
        if (adv[i + 1] === 9 || adv[i + 1] === 8) {
          advertisedName = '';
          for (let j: number = i + 2; j <= i + length; j++) advertisedName += String.fromCharCode(adv[j]);
        }
        i += length + 1;
      }
      const label: string = (advertisedName || '未命名设备').replace(/[\x00-\x1f]/g, '') + ' ' + device.deviceId;
      if (!this.seenDevices.has(device.deviceId) || (advertisedName && this.seenDevices.get(device.deviceId) !== label)) {
        this.seenDevices.set(device.deviceId, label);
        this.raw = '已发现 ' + this.seenDevices.size + ' 个设备：\n' + Array.from(this.seenDevices.values()).slice(0, 12).join('\n');
      }
      if (advertisedName === 'ESP32-Probe' && !this.client && (!this.preferredProbeId || device.deviceId === this.preferredProbeId)) {
        this.deviceId = device.deviceId;
        this.stopScan();
        this.connect(device.deviceId);
        return;
      }
    }
  };

  private onConnection = (event: ble.BLEConnectionChangeState): void => {
    if (event.deviceId !== this.deviceId) return;
    if (event.state === constant.ProfileConnectionState.STATE_CONNECTED) {
      this.cancelReconnect(); this.reconnectAttempts = 0;
      this.connectionRecorded = false;
      this.accessGeneration++;
      this.bluetoothConnected = true;
      this.phase = '已连接，读取状态中';
      this.startRefresh();
      this.readStatus();
    } else if (event.state === constant.ProfileConnectionState.STATE_DISCONNECTED) {
      this.handleDisconnect();
    }
  };

  private handleDisconnect(): void {
    this.accessGeneration++;
    if (this.mtuActive) this.mtuMessage = '蓝牙断开，最终状态未确认';
    this.endMtu();
    if (this.managementActive) this.managementMessage = '蓝牙已断开，任务最终状态未确认';
    this.endManagement();
    if (this.traceActive) this.traceMessage = '蓝牙断开，任务最终状态未确认';
    this.endTrace();
    if (this.dhcpActive) this.dhcpMessage = '蓝牙断开，探测最终状态未确认';
    this.endDhcp(); this.endTrace();
    if (this.scanActive) this.scanMessage = '蓝牙已断开，任务最终状态未确认';
    if (this.portActive) this.portMessage = '蓝牙已断开，任务最终状态未确认';
    if (this.pingActive) this.pingMessage = '蓝牙已断开，任务最终状态未确认';
    if (this.terminalActive) this.terminalMessage = '蓝牙已断开，任务最终状态未确认';
    if (this.httpActive) this.httpMessage = '蓝牙已断开，任务最终状态未确认';
    if (this.networkToolActive) this.networkToolMessage = '蓝牙已断开，任务最终状态未确认';
    if (this.followDhcp) this.configMessage = '蓝牙已断开，请重新确认地址模式';
    this.followDhcp = false;
    if (this.configActive) this.configMessage = '蓝牙已断开，任务最终状态未确认';
    this.endInterfaceBatch();
    this.clearInterfaceWalk();
    if (this.snmpActive) this.snmpMessage = '蓝牙已断开，任务最终状态未确认';
    if (this.ssdpActive) this.ssdpMessage = '蓝牙已断开，任务最终状态未确认';
    if (this.mdnsActive) this.mdnsMessage = '蓝牙已断开，任务最终状态未确认';
    if (this.batchActive) this.batchMessage = '蓝牙已断开，任务最终状态未确认';
    this.scanComplete = false; this.lldpListening = false;
    this.endArpPolling();
    this.endPortPolling();
    this.endPingPolling();
    this.endTerminalPolling();
    this.endHttpPolling();
    this.endNetworkToolPolling();
    this.endConfigPolling();
    this.endSnmpPolling();
    this.endSsdpPolling();
    this.endMdnsPolling();
    this.endBatchPolling();
    this.stopRefresh();
    this.notice = '蓝牙连接已断开，显示数据已失效，请重新连接';
    this.trafficDetails = '蓝牙已断开，等待重新读取';
    this.gatewayTest = this.dnsTest = this.internetTest = '数据已失效';
    this.gatewayElapsed = this.dnsElapsed = this.internetElapsed = '';
    this.bluetoothConnected = false;
    this.resetHotspotStatus();
    this.snmpRows = [];
    this.bridgePort = '';
    this.interfaceIndex = '';
    this.phase = '连接已断开';
    this.cancelReconnect();
    this.closeCurrentClient();
    this.scheduleReconnect();
  }

  private stopScan(): void {
    this.scanGeneration++;
    if (this.scanTimeout !== -1) clearTimeout(this.scanTimeout);
    this.scanTimeout = -1;
    this.preferredProbeId = '';
    if (!this.scanning) return;
    this.scanning = false;
    try { ble.stopBLEScan(); } catch (err) {}
    try { ble.off('BLEDeviceFind', this.onFound); } catch (err) {}
  }

  private connect(id: string): void {
    try {
      this.bluetoothConnected = false;
      this.lastRead = 0;
      this.scanSourceNetwork = '';
      this.scanComplete = false;
      this.phase = '正在连接 ' + id;
      this.client = ble.createGattClientDevice(id, { autoConnect: false });
      const activeClient = this.client;
      this.client.on('BLEConnectionStateChange', (event: ble.BLEConnectionChangeState): void => {
        if (this.client === activeClient) this.onConnection(event);
      });
      if (this.reconnectTimer === -1) this.armConnectTimeout();
      this.client.connect();
    } catch (err) {
      this.cancelReconnect();
      this.closeCurrentClient();
      this.phase = '连接失败：' + String(err);
      this.scheduleReconnect();
    }
  }

  private cancelReconnect(): void {
    if (this.reconnectTimer !== -1) clearTimeout(this.reconnectTimer);
    this.reconnectTimer = -1;
  }

  private closeCurrentClient(): void {
    const previous = this.client;
    if (this.pendingScans?.length && this.scanMessage?.includes('接入确认后自动保存')) {
      this.scanMessage = '接入已变化，未确认的扫描结果已取消自动保存';
    }
    this.pendingScans = [];
    this.ethernetGeneration = -1;
    if (this.lldpBusy || this.lldpControlIo) this.reading = false;
    this.lldpBusy = false; this.lldpControlIo = false; this.lldpStopPending = false;
    this.lldpListening = false;
    this.lldpRows = []; this.lldpReadAt = '未读取'; this.lldpNetwork = '';
    this.lldpMessage = '连接已变化，请重新读取邻居';
    if (this.dhcpIo || this.dhcpActive) {
      if (this.dhcpIo) this.reading = false;
      this.dhcpIo = false;
      this.endDhcp();
      this.dhcpMessage = '蓝牙连接已变化，探测结果未确认';
    }
    if (this.controlIo) { this.controlIo = false; this.reading = false; }
    if (this.configIo || this.followDhcp || this.configActive) {
      if (this.configIo) this.reading = false;
      this.configIo = false;
      this.followDhcp = false;
      this.endConfigPolling();
      this.configMessage = '蓝牙连接已变化，请重新确认地址模式';
    }
    if (this.networkToolIo || this.networkToolActive) {
      if (this.networkToolIo) this.reading = false;
      this.networkToolIo = false;
      this.endNetworkToolPolling();
      this.networkToolMessage = '蓝牙连接已变化，任务结果未确认';
    }
    if (this.snmpIo || this.snmpActive) {
      if (this.snmpIo) this.reading = false;
      this.snmpIo = false;
      this.endInterfaceBatch();
      this.endSnmpPolling();
      this.snmpMessage = '蓝牙连接已变化，SNMP 结果未确认';
    }
    this.client = undefined;
    this.addressSummary = '蓝牙未连接，地址模式待确认';
    if (this.boardBusy) this.reading = false;
    this.boardBusy = false;
    this.boardTransportReady = false;
    this.boardRows = [];
    this.boardMessage = '';
    if (previous && this.statusReadClient === previous) {
      this.statusReadClient = undefined;
      this.reading = false;
    }
    try { previous?.disconnect(); } catch (err) {}
    try { previous?.close(); } catch (err) {}
  }

  private armConnectTimeout(): void {
    this.reconnectTimer = setTimeout(() => {
      this.reconnectTimer = -1;
      this.closeCurrentClient();
      this.phase = '蓝牙连接超时';
      this.scheduleReconnect();
    }, 10000);
  }

  private scheduleReconnect(): void {
    if (!this.reconnectAllowed || !this.deviceId || this.reconnectTimer !== -1) return;
    if (this.reconnectAttempts >= 3) { this.phase = '自动重连未成功，请点击扫描并连接'; return; }
    this.reconnectTimer = setTimeout(() => {
      this.reconnectTimer = -1;
      if (!this.reconnectAllowed) return;
      this.reconnectAttempts++;
      this.phase = '正在重连（' + this.reconnectAttempts + '/3）';
      this.armConnectTimeout();
      this.connect(this.deviceId);
    }, 2000);
  }

  private stopRefresh(): void {
    if (this.refreshTimer !== -1) clearInterval(this.refreshTimer);
    this.refreshTimer = -1;
  }

  private startRefresh(): void {
    this.stopRefresh();
    this.refreshTimer = setInterval(() => {
      const now = Date.now();
      const readElapsed = now - this.statusReadStarted;
      if (this.statusReadClient && this.statusReadClient === this.client &&
        (readElapsed < 0 || readElapsed >= 15000)) {
        this.handleDisconnect();
        this.notice = readElapsed < 0 ? '手机时间已变化，正在重连并重新读取' : '读取探针状态超时，正在重连';
        return;
      }
      const age = now - this.lastRead;
      if (age < 0 || age > 15000) {
        this.notice = age < 0 ? '手机时间已变化，正在刷新网络状态' : '超过 15 秒未读取成功，数据已失效，请重新连接';
        this.gatewayTest = this.dnsTest = this.internetTest = '数据已失效';
      this.gatewayElapsed = this.dnsElapsed = this.internetElapsed = '';
      }
      this.readStatus();
    }, 3000);
  }

  private updateDefaultScanRanges(ip: string, mask: string): void {
    const previous = this.automaticScanRange;
    const range = defaultScanRange(ip, mask);
    if (range[0] === previous[0] && range[1] === previous[1]) return;
    if (this.scanStart === previous[0] && this.scanEnd === previous[1]) {
      this.scanStart = range[0]; this.scanEnd = range[1];
    }
    if (this.batchStart === previous[0] && this.batchEnd === previous[1]) {
      this.batchStart = range[0]; this.batchEnd = range[1];
    }
    this.automaticScanRange = range;
  }

  private clearJobEvents(): void {
    const client = this.eventClient;
    const handler = this.eventHandler;
    this.eventClient = undefined;
    this.eventHandler = undefined;
    if (client && handler) {
      try { client.off('BLECharacteristicChange', handler); } catch (err) {}
    }
  }

  private async subscribeJobEvents(client: ble.GattClientDevice, characteristic: ble.BLECharacteristic): Promise<void> {
    if (this.client !== client || this.eventClient === client) return;
    this.clearJobEvents();
    const handler = (value: ble.BLECharacteristic): void => {
      if (this.eventHandler !== handler || this.client !== client || this.reading || value.characteristicUuid.toLowerCase() !==
          '22000000-7645-5350-3332-2d50524f4253') return;
      const frame = new Uint8Array(value.characteristicValue);
      if (frame.length !== 16 || frame[0] !== 0xa5 || frame[1] !== 0xe0 || frame[3] !== 0 ||
          frame[4] !== 10 || frame[5] !== 0 || frame[11] < 1 || frame[11] > 7) return;
      const job = new DataView(frame.buffer).getUint32(6, true);
      if (job === 0) return;
      if (frame[10] === 1 && job === this.pingJob && this.pingActive) this.pollPing();
      if (frame[10] === 4 && job === this.healthJob && this.managementActive) this.pollManagement();
      if (frame[10] === 3 && job === this.tcpJob && this.portActive) this.pollPort();
      if (frame[10] === 2 && job === this.arpJob && this.scanActive) this.pollArp();
      if (frame[10] === 6 && job === this.traceJob && this.traceActive) this.pollTrace();
      if (frame[10] === 5 && job === this.mtuJob && this.mtuActive) this.pollMtu();
    };
    try {
      this.eventClient = client;
      this.eventHandler = handler;
      client.on('BLECharacteristicChange', handler);
      await client.setCharacteristicChangeNotification(characteristic, true);
    } catch (err) {
      if (this.eventClient === client && this.eventHandler === handler) this.clearJobEvents();
    }
  }

  private async readStatus(): Promise<void> {
    if (!this.client || this.reading) return;
    const activeClient = this.client;
    this.reading = true;
    this.statusReadClient = activeClient;
    this.statusReadStarted = Date.now();
    try {
      const services: Array<ble.GattService> = await activeClient.getServices();
      if (this.client !== activeClient) return;
      const service = services.find(s => s.serviceUuid.toLowerCase() === SERVICE_UUID);
      const characteristic = service?.characteristics.find(c => c.characteristicUuid.toLowerCase() === CHARACTERISTIC_UUID);
      if (!characteristic) {
        this.lastRead = 0;
        this.addressSummary = '未找到状态特征，地址模式待确认';
        if (this.followDhcp) this.configMessage = '无法确认 DHCP 状态。';
        this.phase = '没有找到探针状态特征';
        return;
      }
      const result: ble.BLECharacteristic = await activeClient.readCharacteristicValue(characteristic);
      if (this.client !== activeClient) return;
      const bytes = new Uint8Array(result.characteristicValue);
      let jsonText: string = '';
      for (let i: number = 0; i < bytes.length; i++) jsonText += String.fromCharCode(bytes[i]);
      this.raw = jsonText;
      const data: ProbeStatus = JSON.parse(jsonText) as ProbeStatus;
      const identity: string = data.ip + '/' + data.mask + '/' + data.gw;
      const identityChanged = identity !== this.networkIdentity;
      if (identityChanged) this.changeAccess(identity);
      const age = data.age ?? -1;
      const findingsCurrent = data.link && (data.age === undefined || (age >= 0 && age <= 30));
      if (!data.link) {
        this.dnsAddress = '未获取';
        this.netDetails = '网络详细信息暂不可用';
      }
      this.ip = data.ip;
      if (data.link) this.updateDefaultScanRanges(data.ip, data.mask);
      this.subnetMask = data.mask;
      this.gateway = data.gw;
      if (data.link && data.gw && data.gw !== '0.0.0.0') {
        if (!this.managementIp) this.managementIp = data.gw;
        if (!this.portTarget) this.portTarget = data.gw;
        if (!this.pingTarget) this.pingTarget = data.gw;
        if (!this.terminalTarget) this.terminalTarget = data.gw;
        if (!this.httpTarget) this.httpTarget = data.gw;
        if (!this.networkToolIp) this.networkToolIp = data.gw;
        if (!this.snmpTarget) this.snmpTarget = data.gw;
      }
      this.link = data.link ? '已获取地址' : '未获取地址';
      this.gatewayElapsed = healthElapsed(findingsCurrent ? data.ge : undefined);
      this.dnsElapsed = healthElapsed(findingsCurrent ? data.de : undefined);
      this.internetElapsed = healthElapsed(findingsCurrent ? data.we : undefined);
      this.gatewayTest = !findingsCurrent ? '待检测' : data.ping === 1 ? '有响应' : data.ping === 0 ? '未响应（可能禁 Ping）' : '待检测';
      this.dnsTest = !findingsCurrent ? '待检测' : data.dns === 1 ? '解析成功' : data.dns === 0 ? '解析失败' : '待检测';
      this.internetTest = !findingsCurrent ? '待检测' : data.wan === 1 ? '有响应' : data.wan === 0 ? '未响应（可能禁 Ping）' : '待检测';
      const hotspot = service?.characteristics.find(c => c.characteristicUuid.toLowerCase() === '05000000-7645-5350-3332-2d50524f4253');
      const unified = service?.characteristics.some(c => c.characteristicUuid.toLowerCase() === '20000000-7645-5350-3332-2d50524f4253') &&
        service?.characteristics.some(c => c.characteristicUuid.toLowerCase() === '21000000-7645-5350-3332-2d50524f4253');
      let hotspotText: string = '';
      const hotspotReply = unified ? await this.unifiedTransport.request(activeClient, () => this.client === activeClient, 0x0a) : undefined;
      if (this.client !== activeClient) return;
      if (hotspotReply && hotspotReply.status === 0) {
        hotspotText = hotspotReply.payload;
      } else if (hotspotReply && hotspotReply.status !== 2) {
        throw new Error('统一协议热点查询失败：' + hotspotReply.status);
      } else if (hotspot) {
        const response = await activeClient.readCharacteristicValue(hotspot);
        if (this.client !== activeClient) return;
        hotspotText = util.TextDecoder.create('utf-8').decodeWithStream(new Uint8Array(response.characteristicValue));
      }
      if (hotspotText) {
        const info = JSON.parse(hotspotText) as HotspotStatus;
        this.hotspotOn = info.on; this.hotspotBusy = info.busy;
        this.hotspotSsid = info.ssid || '';
        this.hotspotConfigurable = hotspotReply?.status === 0 && info.configurable === true;
        this.hotspotIp = info.ip || '';
        this.unifiedHotspotControl = hotspotReply?.status === 0 && info.control === true;
        const clientCount = info.clients_known === false || !Number.isInteger(info.clients) || info.clients < 0 ?
          '客户端数量未知' : info.clients + ' 台已连接';
        this.hotspotMessage = info.busy ? '热点正在切换' : info.error ? '热点操作失败，错误码 ' + info.error :
          info.on ? '热点已开启 · ' + clientCount : '热点已关闭';
      }
      let addressPendingNotice = '以太网未获取地址，请检查网线和 DHCP';
      const extra = service?.characteristics.find(c => c.characteristicUuid.toLowerCase() === '0a000000-7645-5350-3332-2d50524f4253');
      let extraText: string = '';
      let networkChanged = false;
      let leasePending = false;
      let modeUncertain = false;
      const extraReply = unified ? await this.unifiedTransport.request(activeClient, () => this.client === activeClient, 2) : undefined;
      if (this.client !== activeClient) return;
      if (extraReply && extraReply.status === 0) {
        this.boardTransportReady = true;
        extraText = extraReply.payload;
      } else if (extraReply?.status === 5 && extraReply.payload === '{"error":"network_changed"}') {
        networkChanged = true;
      } else if (extraReply && extraReply.status !== 2) {
        throw new Error('统一协议状态查询失败：' + extraReply.status);
      } else if (extra) {
        const response = await activeClient.readCharacteristicValue(extra);
        if (this.client !== activeClient) return;
        extraText = util.TextDecoder.create('utf-8').decodeWithStream(new Uint8Array(response.characteristicValue));
      }
      if (extraText) {
        const info = JSON.parse(extraText) as NetInfo;
        if (info.link_generation !== undefined) {
          const generation = info.link_generation;
          if (!Number.isInteger(generation) || generation < 0 || generation > 4294967295) {
            throw new Error('以太网链路计数无效');
          }
          if (this.ethernetGeneration >= 0 && generation !== this.ethernetGeneration && !identityChanged) {
            this.changeAccess(identity);
            networkChanged = true;
          }
          this.ethernetGeneration = generation;
        }
        modeUncertain = info.static === null;
        leasePending = info.lease_pending === true;
        const differentAddress = (info.ip !== undefined && info.ip !== data.ip) ||
          (info.mask !== undefined && info.mask !== data.mask) ||
          (info.gw !== undefined && info.gw !== data.gw);
        if (differentAddress || (data.link && info.up === false)) {
          networkChanged = true;
        }
        if (!networkChanged) {
          this.queuedHealthSupported = extraReply?.status === 0 && info.queued_health === true;
          this.queuedTcpSupported = extraReply?.status === 0 && info.queued_tcp === true;
          this.queuedArpSupported = extraReply?.status === 0 && info.queued_arp === true;
          this.queuedTraceSupported = extraReply?.status === 0 && info.queued_trace === true;
          this.queuedMtuSupported = extraReply?.status === 0 && info.queued_mtu === true;
          this.neighborsSupported = extraReply?.status === 0 && info.neighbors === true;
          this.dhcpSupported = extraReply?.status === 0 && info.dhcp_probe === true;
          this.guardIp = info.guard_ip === true && info.link_generation !== undefined;
          this.setIpSupported = extraReply?.status === 0 && info.set_ip === true;
          this.systemControl = extraReply?.status === 0 && info.system_control === true;
          if (info.up === false) {
            addressPendingNotice = '以太网链路未连接，请检查网线';
          } else if (info.up === true) {
            addressPendingNotice = info.static ? '以太网已连接，等待静态地址生效' :
              '以太网已连接，尚未获得 DHCP 租约，探针会继续尝试';
          }
          this.trafficDetails = info.rx_packets === undefined && info.tx_packets === undefined &&
            info.rx_bytes === undefined && info.tx_bytes === undefined && info.rx_errors === undefined &&
            info.tx_errors === undefined ? '当前固件未提供流量计数' :
            '接收帧：' + trafficCounter(info.rx_packets) + ' · 发送帧：' + trafficCounter(info.tx_packets) +
            '\n接收字节：' + trafficCounter(info.rx_bytes) + ' · 发送字节：' + trafficCounter(info.tx_bytes) +
            '\n接收入栈失败：' + trafficCounter(info.rx_errors) + ' · 发送失败：' + trafficCounter(info.tx_errors);
          const mode = info.static === true ? '静态 IP' : info.static === false ? 'DHCP' : '模式未知';
          this.addressSummary = modeUncertain ? '地址模式未确认，请等待配置完成或重新设置' : mode + ' · ' + (info.up === false ? '网线未连接' :
            !data.link || !data.ip || data.ip === '0.0.0.0' ? '等待地址' :
            leasePending ? '正在确认租约' : data.ip);
          if (this.followDhcp) {
            if (info.static === true) {
              this.configMessage = '探针仍报告静态 IP，请检查地址模式。';
            } else if (info.static === false) {
              this.configMessage = info.up === false ? '已恢复 DHCP，请接入网线。' :
                !data.link || !data.ip || data.ip === '0.0.0.0' ? '已恢复 DHCP，正在等待地址。' :
                leasePending ? '已恢复 DHCP，正在读取租约。' : '已恢复 DHCP 并获取地址，当前地址见总览。';
              if (info.up !== false && data.link && data.ip && data.ip !== '0.0.0.0' && !leasePending) {
                this.followDhcp = false;
              }
            } else {
              this.configMessage = '当前固件未提供地址模式，无法确认 DHCP 状态。';
            }
          }
          const addressConfirmed = data.link && !leasePending && !modeUncertain;
          const hasDns = addressConfirmed && info.dns && info.dns !== '0.0.0.0';
          const hasLease = addressConfirmed && info.static === false && info.dhcp_server && info.dhcp_server !== '0.0.0.0';
          this.dnsAddress = hasDns ? info.dns : leasePending || modeUncertain ? '未确认' : '未获取';
          if (addressConfirmed && typeof info.dns === 'string' && info.dns.length > 0 &&
            this.recordedDns !== this.dnsAddress && this.connectionRecorded) {
            this.connectionRecorded = false;
          }
          if (addressConfirmed && !this.staticIp) { this.staticIp = this.ip; this.staticMask = this.subnetMask; this.staticGateway = this.gateway; this.staticDns = hasDns ? info.dns : ''; }
          this.netDetails = '地址模式：' + mode + '\nMAC：' + info.mac + '\n链路：' + (info.up ? info.speed + ' Mbps · ' + (info.full_duplex === 1 ? '全双工' : info.full_duplex === 0 ? '半双工' : '双工未知') : '未连接') + '\nDHCP 服务器：' + (hasLease ? info.dhcp_server : '未获取') + '\n租期：' + (leasePending ? '读取中' : hasLease && info.lease_seconds ? info.lease_seconds + ' 秒' : '未获取') + '\n运行：' + info.uptime + ' 秒';
        }
      } else {
        this.dnsAddress = '未提供';
        this.addressSummary = '当前固件未提供地址模式';
        if (this.followDhcp) this.configMessage = '无法确认 DHCP 状态。';
        this.netDetails = '当前固件未提供租约详情';
        this.trafficDetails = '当前固件未提供流量计数';
      }
      if (networkChanged) {
        if (this.followDhcp) this.configMessage = '网络状态变化，正在重新确认地址。';
        this.link = '正在确认地址';
        this.dnsAddress = '未获取';
        this.addressSummary = '网络状态变化，正在重新确认地址';
        this.netDetails = '正在重新读取租约';
        this.lastRead = 0;
        this.gatewayTest = this.dnsTest = this.internetTest = '待检测';
        this.gatewayElapsed = this.dnsElapsed = this.internetElapsed = '';
        this.notice = '读取期间以太网状态已变化，正在重新读取';
        return;
      }
      this.leaseReadPending = leasePending || modeUncertain;
      const lldp = service?.characteristics.find(c => c.characteristicUuid.toLowerCase() === '11000000-7645-5350-3332-2d50524f4253');
      try {
        if (this.neighborsSupported) {
          const state = await this.neighborRequest(JSON.stringify({ op: 'status' }));
          if (this.client !== activeClient) return;
          this.lldpListening = state.listening === true;
          if (state.listen_error) this.lldpMessage = '监听或过滤恢复错误 ' + state.listen_error;
          else if (this.lldpMessage === '邻居监听状态读取失败，等待下次刷新。') this.lldpMessage = '监听状态已更新';
        } else if (lldp) {
          const response = await activeClient.readCharacteristicValue(lldp);
          if (this.client !== activeClient) return;
          const state = JSON.parse(util.TextDecoder.create('utf-8').decodeWithStream(new Uint8Array(response.characteristicValue))) as LldpPage;
          this.lldpListening = state.listening || false;
          if (state.listen_error) this.lldpMessage = '监听或过滤恢复错误 ' + state.listen_error;
          else if (this.lldpMessage === '邻居监听状态读取失败，等待下次刷新。') this.lldpMessage = '监听状态已更新';
        }
      } catch (err) {
        if (this.client !== activeClient) return;
        this.lldpMessage = '邻居监听状态读取失败，等待下次刷新。';
      }
      this.lastRead = Date.now();
      const eventCharacteristic = service?.characteristics.find(c => c.characteristicUuid.toLowerCase() ===
        '22000000-7645-5350-3332-2d50524f4253');
      if (eventCharacteristic) this.subscribeJobEvents(activeClient, eventCharacteristic);
      this.updated = new Date().toLocaleTimeString();
      if (modeUncertain) {
        this.notice = '地址模式未确认，暂停保存快照。若配置已结束，请重新设置静态 IP 或恢复 DHCP。';
      } else if (!data.link) {
        this.notice = addressPendingNotice;
      } else if (age < 0) {
        this.notice = '正在等待本轮网络检测';
      } else if (age > 30) {
        this.notice = '网络检测结果已过期，等待探针完成新一轮检测';
      } else {
        this.updated += '（网络检测约 ' + age + ' 秒前）';
        const warnings: string[] = [];
        if (data.ping === 0) warnings.push('网关未响应 Ping');
        if (data.dns === 0) warnings.push('DNS 解析失败');
        if (data.wan === 0) warnings.push('外网未响应 Ping');
        this.notice = warnings.length ? warnings.join('；') + '。Ping 无响应也可能是网络屏蔽。' : '网络检测正常';
      }
      if (findingsCurrent && data.gl !== undefined && data.gl >= 0) this.gatewayTest += ' · 丢包 ' + data.gl + '%' + (data.gm !== undefined && data.gm >= 0 ? ' · 平均 ' + data.gm + ' ms' : '');
      if (findingsCurrent && data.wl !== undefined && data.wl >= 0) this.internetTest += ' · 丢包 ' + data.wl + '%' + (data.wm !== undefined && data.wm >= 0 ? ' · 平均 ' + data.wm + ' ms' : '');
      this.phase = '已连接 · 每 3 秒自动刷新';
      if (this.deviceId && this.lastProbeId !== this.deviceId) this.rememberProbe(this.deviceId);
      if (data.link && !modeUncertain && !leasePending && !this.historyBusy && (!this.connectionRecorded || this.pendingScans?.length)) {
        this.saveSnapshot(true);
      }
    } catch (err) {
      if (this.client === activeClient) {
        this.lastRead = 0;
        this.addressSummary = '读取失败，地址模式待确认';
        if (this.followDhcp) this.configMessage = '正在重新确认 DHCP 状态。';
        this.phase = '读取失败：' + String(err);
        this.notice = '读取失败，当前显示为上次数据，正在重试';
      }
    } finally {
      if (this.statusReadClient === activeClient) {
        this.statusReadClient = undefined;
        this.reading = false;
      }
    }
  }

  private changeAccess(identity: string): void {
    if (this.pendingScans?.length && this.scanMessage?.includes('接入确认后自动保存')) {
      this.scanMessage = '接入已变化，未确认的扫描结果已取消自动保存';
    }
    this.pendingScans = [];
    this.accessGeneration++;
    this.clearInterfaceWalk();
    this.lldpRows = []; this.lldpNetwork = ''; this.lldpReadAt = '未读取';
    this.lldpMessage = '网络信息已变化，请重新读取邻居';
    this.scanRows = []; this.scanComplete = false; this.scanSourceNetwork = '';
    this.connectionRecorded = false; this.networkIdentity = identity;
    this.bridgePort = ''; this.interfaceIndex = '';
  }

  private async scanCommand(bytes: number[], uuid: string = '03000000-7645-5350-3332-2d50524f4253'): Promise<ble.BLECharacteristic> {
    if (!this.client) throw new Error('请先连接探针');
    const activeClient = this.client;
    const services = await activeClient.getServices();
    if (this.client !== activeClient) throw new Error('蓝牙会话已变化，命令未发送');
    const characteristic = services.find(s => s.serviceUuid.toLowerCase() === SERVICE_UUID)?.characteristics.find(c => c.characteristicUuid.toLowerCase() === uuid);
    if (!characteristic) throw new Error('请更新探针固件后重新连接');
    characteristic.characteristicValue = new Uint8Array(bytes).buffer as ArrayBuffer;
    await activeClient.writeCharacteristicValue(characteristic, ble.GattWriteType.WRITE);
    if (this.client !== activeClient) throw new Error('命令发送期间蓝牙会话变化，执行结果未确认');
    return characteristic;
  }

  private ipBytes(value: string): number[] {
    const parts = value.trim().split('.');
    if (parts.length !== 4 || parts.some(p => !/^\d{1,3}$/.test(p) || Number(p) > 255)) throw new Error('请输入正确的 IPv4 地址');
    return parts.map(p => Number(p));
  }

  private async beginArp(): Promise<void> {
    if (this.reading || this.foregroundBusy()) return;
    const rangeStart = this.scanStart;
    const rangeEnd = this.scanEnd;
    const network = this.networkIdentity;
    const generation = this.accessGeneration;
    const source: ResultSource = this.captureSource('ARP', rangeStart + ' - ' + rangeEnd);
    this.stopRefresh(); this.reading = true;
    try {
      validateScanRange(this.scanStart, this.scanEnd, this.ip, this.subnetMask);
      const client = this.client;
      const start = this.ipBytes(this.scanStart), end = this.ipBytes(this.scanEnd);
      if (this.queuedArpSupported && client) {
        const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x17,
          JSON.stringify({ op: 'submit_arp', start: start.join('.'), end: end.join('.') }));
        if (this.client !== client) return;
        if (reply.status !== 0) throw new Error('任务提交失败，状态 ' + reply.status);
        const job = JSON.parse(reply.payload) as QueuedArp;
        if (!Number.isInteger(job.job) || job.job <= 0 || job.state !== 1) throw new Error('任务编号无效');
        this.arpJob = job.job;
      } else {
        await this.scanCommand([4, ...start, ...end]);
        if (this.client !== client) return;
      }
      this.recordSource(source);
      this.scanCursor = 0; this.scanTask = -1; this.scanRows = []; this.scanActive = true;
      this.scanSourceStart = rangeStart; this.scanSourceEnd = rangeEnd; this.scanSourceNetwork = network; this.scanGenerationAtStart = generation; this.scanComplete = false;
      this.scanMessage = this.arpJob ? '已提交，等待扫描' : '扫描已启动';
      this.scanTimer = setInterval(() => this.pollArp(), 1000);
    } catch (err) { this.scanMessage = '启动失败：' + String(err); this.startRefresh(); }
    finally { this.reading = false; }
  }

  private async pollArp(): Promise<void> {
    if (this.reading || !this.client) return;
    if (this.arpStopPending) { await this.stopArp(); return; }
    const client = this.client;
    const jobId = this.arpJob;
    this.reading = true;
    try {
      let page: ScanPage | undefined;
      let job: QueuedArp | undefined;
      if (jobId) {
        const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x17,
          JSON.stringify({ op: 'read', job: jobId, index: this.scanCursor }));
        if (this.client !== client || !this.scanActive || this.arpJob !== jobId) return;
        if (reply.status !== 0) throw new Error('任务读取失败，状态 ' + reply.status);
        job = JSON.parse(reply.payload) as QueuedArp;
        if (job.job !== jobId || !Number.isInteger(job.state) || job.state < 1 || job.state > 7) throw new Error('任务已变化');
        if (job.state === 1) {
          this.scanMessage = '等待执行 · 队列第 ' + (job.position ?? 1) + ' 位' +
            (job.wait === 'hotspot' ? ' · 等待热点关闭' : '');
          return;
        }
        page = job.result;
      } else {
        const characteristic = await this.scanCommand([20, this.scanCursor & 255, this.scanCursor >> 8]);
        const result = await client.readCharacteristicValue(characteristic);
        if (this.client !== client || !this.scanActive) return;
        let text = '';
        for (const byte of new Uint8Array(result.characteristicValue)) text += String.fromCharCode(byte);
        page = JSON.parse(text) as ScanPage;
      }
      if (!page) {
        if (job && job.state >= 4) {
          this.scanMessage = job.state === 5 ? '已取消' : '扫描结果未读取 · 状态 ' + job.state;
          await this.finishQueuedArp(client, jobId);
        }
        return;
      }
      if (page.network_changed === true && page.state === 4 && page.count === 0) {
        if (this.scanTask !== -1 && this.scanTask !== page.task) throw new Error('扫描任务已变化，请重新扫描');
        this.scanRows = [];
        this.scanCursor = 0;
        this.scanComplete = false;
        this.scanMessage = '以太网接入已变化，请重新扫描';
        if (job && job.state >= 4) await this.finishQueuedArp(client, jobId);
        else if (!job) { this.endArpPolling(); this.startRefresh(); }
        return;
      }
      if (!Array.isArray(page.rows) || page.next !== this.scanCursor + page.rows.length ||
        page.count < page.next || page.count > 1024 || page.rows.length > 3) throw new Error('扫描分页无效');
      if (this.scanTask !== -1 && this.scanTask !== page.task) throw new Error('扫描任务已变化，请重新扫描');
      this.scanTask = page.task;
      this.scanComplete = (!job || job.state === 4) && page.state === 2 && page.done === page.total && page.next === page.count && this.scanRows.length + page.rows.length === page.count && this.scanGenerationAtStart === this.accessGeneration && this.scanSourceNetwork === this.networkIdentity;
      this.scanRows = this.scanRows.concat(page.rows); this.scanCursor = page.next;
      let phase = page.error ? '扫描中止 · 错误 ' + page.error : '网络已变化，扫描中止';
      if (page.state === 1) phase = '扫描中';
      else if (page.state === 2) {
        phase = this.scanComplete ? '扫描完成' :
          this.scanCursor < page.count ? '正在读取扫描结果' : '扫描结果不完整';
      } else if (page.state === 3) phase = '已取消';
      if (job?.state === 3) phase = '正在停止';
      if (job?.state === 5) phase = '已取消';
      if (job && job.state >= 6) phase = '扫描中止 · 错误 ' + job.reason;
      this.scanMessage = phase + ' · ' + page.done + '/' + page.total + ' · 发现 ' + page.count + ' 台 · ' + (page.ms / 1000).toFixed(1) + ' 秒';
      if (this.scanComplete && !page.error && page.total > 0 && this.pendingScans) {
        if (this.pendingScans.length >= 8) {
          this.scanMessage += ' · 待保存列表已满，本轮请手动保存快照';
        } else {
          this.pendingScans.push({ generation: this.accessGeneration, created: Date.now(),
          hosts: JSON.stringify(this.scanRows), start: this.scanSourceStart, end: this.scanSourceEnd });
          this.scanMessage += ' · 接入确认后自动保存';
        }
      }
      if (job && job.state >= 4 && this.scanCursor >= page.count) {
        await this.finishQueuedArp(client, jobId);
      } else if (!job && page.state !== 1 && this.scanCursor >= page.count) {
        this.endArpPolling();
        this.startRefresh();
      }
    } catch (err) { if (this.client !== client || !this.scanActive) return; this.scanComplete = false; this.scanMessage = '读取扫描失败：' + String(err); this.endArpPolling(); this.startRefresh(); }
    finally {
      this.reading = false;
      if (this.arpStopPending && this.scanActive && this.client === client) await this.stopArp();
    }
  }

  private async finishQueuedArp(client: ble.GattClientDevice, job: number): Promise<void> {
    try {
      const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x17,
        JSON.stringify({ op: 'ack', job: job }));
      if (reply.status !== 0 && this.client === client) this.scanMessage += ' · 结果释放未确认';
    } catch (err) {
      if (this.client === client) this.scanMessage += ' · 结果释放未确认';
    }
    if (this.client === client) { this.endArpPolling(); this.startRefresh(); }
  }

  private endArpPolling(): void {
    if (this.scanTimer !== -1) clearInterval(this.scanTimer);
    this.scanTimer = -1; this.scanActive = false; this.arpJob = 0; this.arpStopPending = false;
  }

  private async stopArp(): Promise<void> {
    const client = this.client;
    if (!this.scanActive || !client) return;
    if (this.reading) {
      this.arpStopPending = true;
      this.scanMessage = '等待当前蓝牙读取结束后停止';
      return;
    }
    this.arpStopPending = false;
    this.reading = true;
    try {
      if (this.arpJob) {
        const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x17,
          JSON.stringify({ op: 'cancel', job: this.arpJob }));
        if (reply.status !== 0) throw new Error('状态 ' + reply.status);
      } else {
        await this.scanCommand([5]);
      }
      if (this.client === client) this.scanMessage = '正在停止扫描';
    } catch (err) {
      if (this.client === client) this.scanMessage = '停止失败：' + String(err);
    } finally { this.reading = false; }
  }

  private async beginPort(): Promise<void> {
    if (this.reading || this.foregroundBusy()) return;
    const source: ResultSource = this.captureSource('TCP', this.portTarget + ' ports=' + this.portInput);
    this.stopRefresh(); this.reading = true;
    const uuid: string = '04000000-7645-5350-3332-2d50524f4253';
    try {
      const parts = this.portInput.split(/[,，\s]+/).filter(p => p.length > 0);
      if (!parts.length || parts.length > 64 || parts.some(p => !/^\d{1,5}$/.test(p) || Number(p) < 1 || Number(p) > 65535)) throw new Error('请输入 1–64 个端口，范围 1–65535');
      const ports: number[] = [];
      for (const part of parts) if (!ports.includes(Number(part))) ports.push(Number(part));
      const client = this.client;
      const ip = this.ipBytes(this.portTarget);
      if (this.queuedTcpSupported && client) {
        const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x17,
          JSON.stringify({ op: 'submit_tcp', ip: ip.join('.'), ports: ports }));
        if (this.client !== client) return;
        if (reply.status !== 0) throw new Error('任务提交失败，状态 ' + reply.status);
        const job = JSON.parse(reply.payload) as QueuedTcp;
        if (!Number.isInteger(job.job) || job.job <= 0 || job.state !== 1) throw new Error('任务编号无效');
        this.tcpJob = job.job;
      } else {
        await this.scanCommand([7, ...ip], uuid);
        for (let i: number = 0; i < ports.length; i += 8) {
          const packet: number[] = [8];
          for (const port of ports.slice(i, i + 8)) { packet.push(port & 255); packet.push(port >> 8); }
          await this.scanCommand(packet, uuid);
        }
        await this.scanCommand([9], uuid);
        if (this.client !== client) return;
      }
      this.recordSource(source);
      this.portCursor = 0; this.portTask = -1; this.portRows = []; this.portActive = true;
      this.portMessage = this.tcpJob ? '已提交，等待扫描' : '扫描已启动'; this.portTimer = setInterval(() => this.pollPort(), 1000);
    } catch (err) { this.portMessage = '启动失败：' + String(err); this.startRefresh(); }
    finally { this.reading = false; }
  }

  private async pollPort(): Promise<void> {
    if (this.reading || !this.client) return;
    if (this.tcpStopPending) { await this.stopPort(); return; }
    const client = this.client;
    const jobId = this.tcpJob;
    this.reading = true;
    try {
      let page: PortPage | undefined;
      let job: QueuedTcp | undefined;
      if (jobId) {
        const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x17,
          JSON.stringify({ op: 'read', job: jobId, index: this.portCursor }));
        if (this.client !== client || !this.portActive || this.tcpJob !== jobId) return;
        if (reply.status !== 0) throw new Error('任务读取失败，状态 ' + reply.status);
        job = JSON.parse(reply.payload) as QueuedTcp;
        if (job.job !== jobId || !Number.isInteger(job.state) || job.state < 1 || job.state > 7) throw new Error('任务已变化');
        if (job.state === 1) {
          this.portMessage = '等待执行 · 队列第 ' + (job.position ?? 1) + ' 位' +
            (job.wait === 'hotspot' ? ' · 等待热点关闭' : '');
          return;
        }
        page = job.result;
      } else {
        const characteristic = await this.scanCommand([21, this.portCursor & 255, this.portCursor >> 8], '04000000-7645-5350-3332-2d50524f4253');
        const result = await client.readCharacteristicValue(characteristic);
        if (this.client !== client || !this.portActive) return;
        let text = '';
        for (const byte of new Uint8Array(result.characteristicValue)) text += String.fromCharCode(byte);
        page = JSON.parse(text) as PortPage;
      }
      if (!page) {
        if (job && job.state >= 4) {
          this.portMessage = job.state === 5 ? '已取消' : '扫描结果未读取 · 状态 ' + job.state;
          await this.finishQueuedTcp(client, jobId);
        }
        return;
      }
      if (page.network_changed === true && page.state === 4 && page.done === 0) {
        if (this.portTask !== -1 && this.portTask !== page.task) throw new Error('扫描任务已变化，请重新扫描');
        this.portRows = [];
        this.portCursor = 0;
        this.portMessage = '以太网接入已变化，请重新扫描';
        if (job && job.state >= 4) await this.finishQueuedTcp(client, jobId);
        else if (!job) { this.endPortPolling(); this.startRefresh(); }
        return;
      }
      if (!Array.isArray(page.rows) || page.next !== this.portCursor + page.rows.length ||
        page.done < page.next || page.done > page.total || page.total > 64 || page.rows.length > 5) throw new Error('扫描分页无效');
      if (this.portTask !== -1 && this.portTask !== page.task) throw new Error('扫描任务已变化，请重新扫描');
      this.portTask = page.task;
      this.portRows = this.portRows.concat(page.rows); this.portCursor = page.next;
      let phase = '网络已变化，扫描中止';
      if (page.state === 1) phase = '扫描中';
      else if (page.state === 2) {
        phase = this.portCursor < page.done ? '正在读取扫描结果' : '扫描完成';
      } else if (page.state === 3) phase = '已取消';
      if (job?.state === 3) phase = '正在停止';
      if (job?.state === 5) phase = '已取消';
      if (job && job.state >= 6) phase = '扫描中止 · 错误 ' + job.reason;
      this.portMessage = phase + ' · ' + page.done + '/' + page.total + ' · ' + (page.ms / 1000).toFixed(1) + ' 秒';
      if (job && job.state >= 4 && this.portCursor >= page.done) {
        await this.finishQueuedTcp(client, jobId);
      } else if (!job && page.state !== 1 && this.portCursor >= page.done) {
        this.endPortPolling();
        this.startRefresh();
      }
    } catch (err) { if (this.client !== client || !this.portActive) return; this.portMessage = '读取扫描失败：' + String(err); this.endPortPolling(); this.startRefresh(); }
    finally {
      this.reading = false;
      if (this.tcpStopPending && this.portActive && this.client === client) await this.stopPort();
    }
  }

  private async finishQueuedTcp(client: ble.GattClientDevice, job: number): Promise<void> {
    try {
      const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x17,
        JSON.stringify({ op: 'ack', job: job }));
      if (reply.status !== 0 && this.client === client) this.portMessage += ' · 结果释放未确认';
    } catch (err) {
      if (this.client === client) this.portMessage += ' · 结果释放未确认';
    }
    if (this.client === client) { this.endPortPolling(); this.startRefresh(); }
  }

  private endPortPolling(): void {
    if (this.portTimer !== -1) clearInterval(this.portTimer);
    this.portTimer = -1; this.portActive = false; this.tcpJob = 0; this.tcpStopPending = false;
  }

  private async stopPort(): Promise<void> {
    const client = this.client;
    if (!this.portActive || !client) return;
    if (this.reading) {
      this.tcpStopPending = true;
      this.portMessage = '等待当前蓝牙读取结束后停止';
      return;
    }
    this.tcpStopPending = false;
    this.reading = true;
    try {
      if (this.tcpJob) {
        const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x17,
          JSON.stringify({ op: 'cancel', job: this.tcpJob }));
        if (reply.status !== 0) throw new Error('状态 ' + reply.status);
      } else {
        await this.scanCommand([10], '04000000-7645-5350-3332-2d50524f4253');
      }
      if (this.client === client) this.portMessage = '正在停止扫描';
    } catch (err) {
      if (this.client === client) this.portMessage = '停止失败：' + String(err);
    } finally { this.reading = false; }
  }

  private portLabel(row: PortRow): string {
    return row.port + '（' + this.portService(row.port) + '）：' + (row.status === 1 ? '开放' : row.status === 2 ? '连接被拒绝' : row.status === 3 ? '超时（可能过滤或不可达）' : row.status === 5 ? '连接被重置（目标或中间设备拒绝）' : '网络错误 ' + row.error);
  }

  private portService(port: number): string {
    switch (port) {
      case 22: return '常用 SSH';
      case 23: return '常用 Telnet';
      case 80: return '常用 HTTP';
      case 443: return '常用 HTTPS';
      case 445: return '常用 SMB';
      case 3389: return '常用远程桌面';
      case 8080: return '常用 HTTP 备用';
      case 8443: return '常用 HTTPS 备用';
      case 554: return '常用 RTSP';
      default: return '自定义端口';
    }
  }

  private usePortPreset(ports: string): void {
    if (!this.foregroundBusy()) this.portInput = ports;
  }

  private resetHotspotStatus(): void {
    if (this.controlIo) { this.controlIo = false; this.reading = false; }
    this.systemMessage = '';
    this.clearJobEvents();
    this.hotspotOn = false;
    this.hotspotBusy = false;
    this.hotspotSsid = '';
    this.hotspotConfigurable = false;
    this.neighborsSupported = false;
    this.dhcpSupported = false;
    this.guardIp = false;
    this.setIpSupported = false;
    this.systemControl = false;
    this.queuedHealthSupported = false;
    this.queuedTcpSupported = false;
    this.queuedArpSupported = false;
    this.queuedTraceSupported = false;
    this.queuedMtuSupported = false;
    this.systemBusy = false;
    this.hotspotNameInput = '';
    this.hotspotPasswordInput = '';
    this.hotspotConfigMessage = '';
    this.hotspotIp = '';
    this.unifiedHotspotControl = false;
    this.hotspotMessage = '连接后读取热点状态';
  }

  private confirmSystemAction(reset: boolean): void {
    const client = this.client;
    if (!client || !this.systemControl) return;
    this.getUIContext().showAlertDialog({
      title: reset ? '恢复探针出厂配置' : '重启探针',
      message: reset ? '将清除板上的静态网络和热点设置，恢复 DHCP 和默认热点配置。探针随后重启。' : '探针将重启，蓝牙会暂时断开。',
      primaryButton: { value: '取消', action: () => {} },
      secondaryButton: { value: reset ? '确认恢复' : '确认重启', action: () => { if (this.client === client) this.sendSystemAction(reset); } }
    });
  }

  private async sendSystemAction(reset: boolean): Promise<void> {
    const client = this.client;
    if (!client || !this.systemControl || this.systemBusy || this.foregroundBusy() || this.hotspotOn || this.hotspotBusy) return;
    if (this.reading) {
      this.systemMessage = '正在读取蓝牙数据，请稍后再试';
      return;
    }
    this.stopRefresh();
    this.controlIo = true; this.reading = true;
    this.systemBusy = true;
    let accepted = false;
    try {
      const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x1f,
        JSON.stringify({ op: reset ? 'factory_reset' : 'reboot' }));
      if (this.client !== client) return;
      accepted = reply.status === 0;
      this.systemMessage = accepted ? '探针已接受请求，等待重启' :
        reply.status === 3 ? '探针忙，请关闭热点或等待任务结束' : '探针拒绝请求，状态 ' + reply.status;
    } catch (err) {
      if (this.client === client) this.systemMessage = '请求结果未确认，请重新连接探针检查状态';
    } finally {
      if (this.client === client) { this.controlIo = false; this.reading = false; }
      if (this.client === client && !accepted) {
        this.systemBusy = false;
        this.startRefresh();
      }
    }
  }

  private async saveHotspotSettings(): Promise<void> {
    const client = this.client;
    if (!client || !this.hotspotConfigurable || this.hotspotOn || this.hotspotBusy || this.foregroundBusy()) return;
    if (this.reading) {
      this.hotspotConfigMessage = '正在读取蓝牙数据，请稍后保存';
      return;
    }
    const ssid = this.hotspotNameInput.trim() || this.hotspotSsid;
    const password = this.hotspotPasswordInput;
    if (!/^[ -~]{1,32}$/.test(ssid) || ssid.includes('"') || ssid.includes(String.fromCharCode(92)) ||
        !/^[ -~]{8,63}$/.test(password)) {
      this.hotspotConfigMessage = '名称须为 1–32 位可打印 ASCII，不能含引号或反斜杠。密码须为 8–63 位可打印 ASCII。';
      return;
    }
    this.hotspotPasswordInput = '';
    this.controlIo = true; this.reading = true;
    this.stopRefresh();
    try {
      const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x09,
        JSON.stringify({ ssid: ssid, pass: password }));
      if (this.client !== client) return;
      if (reply.status === 0) {
        this.hotspotNameInput = '';
        this.hotspotSsid = ssid;
        this.hotspotConfigMessage = '热点设置已保存，下次开启时生效';
      } else {
        this.hotspotConfigMessage = reply.status === 3 ? '请关闭热点并等待切换完成后保存' : '探针拒绝保存，状态 ' + reply.status;
      }
    } catch (err) {
      if (this.client === client) this.hotspotConfigMessage = '保存结果未确认，请重新连接并检查热点名称';
    } finally {
      if (this.client === client) { this.controlIo = false; this.reading = false; }
      if (this.client === client) this.startRefresh();
    }
  }

  private async setHotspot(on: boolean): Promise<void> {
    const client = this.client;
    if (!client || (on && this.foregroundBusy()) || this.hotspotBusy) return;
    if (this.reading) {
      this.hotspotMessage = '正在读取蓝牙数据，请稍后再试';
      return;
    }
    this.stopRefresh(); this.controlIo = true; this.reading = true;
    try {
      if (this.unifiedHotspotControl) {
        const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x09, JSON.stringify({ on: on }));
        if (this.client !== client) return;
        if (reply.status !== 0) {
          this.hotspotMessage = reply.status === 3 ? '探针忙，请稍后再试' : '探针拒绝热点请求，状态 ' + reply.status;
          return;
        }
      } else {
        await this.scanCommand([on ? 1 : 0], '05000000-7645-5350-3332-2d50524f4253');
      }
      if (this.client !== client) return;
      this.hotspotBusy = true; this.hotspotMessage = '请求已提交，正在切换热点';
    } catch (err) {
      if (this.client === client) this.hotspotMessage = '热点切换结果未确认，请刷新状态或重新连接。' + String(err);
    } finally {
      if (this.client === client) { this.controlIo = false; this.reading = false; }
      if (this.client === client) this.startRefresh();
    }
  }

  private async beginPing(): Promise<void> {
    if (this.reading || this.foregroundBusy()) return;
    if (this.link === '未获取地址') {
      this.pingMessage = '探针以太网尚未获取地址，请检查网线和地址配置';
      return;
    }
    const source: ResultSource = this.captureSource('Ping', this.pingTarget + ' count=' + this.pingCount);
    this.stopRefresh(); this.reading = true;
    try {
      if (!/^\d{1,3}$/.test(this.pingCount) || Number(this.pingCount) < 1 || Number(this.pingCount) > 100) throw new Error('次数须为 1–100');
      const client = this.client;
      if (!client) throw new Error('请先连接探针');
      const address = this.ipBytes(this.pingTarget);
      const count = Number(this.pingCount);
      const services = await client.getServices();
      if (this.client !== client) return;
      const service = services.find(item => item.serviceUuid.toLowerCase() === SERVICE_UUID);
      const hasQueueTransport = service?.characteristics.some(item => item.characteristicUuid.toLowerCase() === '20000000-7645-5350-3332-2d50524f4253') &&
        service?.characteristics.some(item => item.characteristicUuid.toLowerCase() === '21000000-7645-5350-3332-2d50524f4253');
      const response = hasQueueTransport ? await this.unifiedTransport.request(client, () => this.client === client, 0x17,
        JSON.stringify({ op: 'submit', ip: address.join('.'), count: count })) : undefined;
      if (this.client !== client) return;
      if (!response || response.status === 2) {
        if (this.hotspotOn || this.hotspotBusy) throw new Error('当前固件不支持热点开启时排队，请先关闭热点');
        await this.scanCommand([6, ...address, count], '06000000-7645-5350-3332-2d50524f4253');
      } else {
        if (response.status !== 0) throw new Error(response.status === 3 ? '队列已满' : '探针拒绝任务，状态 ' + response.status);
        const submitted = JSON.parse(response.payload) as QueuedPing;
        if (!Number.isInteger(submitted.job) || submitted.job < 1 || submitted.job > 4294967295 || submitted.state !== 1) {
          throw new Error('入队回执无效');
        }
        this.pingJob = submitted.job;
      }
      this.recordSource(source);
      this.pingActive = true; this.pingTask = -1; this.pingMessage = this.pingJob ? '等待执行' : 'Ping 已启动'; this.pingStats = '';
      this.pingTimer = setInterval(() => this.pollPing(), 1000);
    } catch (err) { this.pingMessage = '启动失败：' + String(err); this.startRefresh(); }
    finally { this.reading = false; }
  }

  private async pollPing(): Promise<void> {
    if (this.reading || !this.client || !this.pingActive) return;
    if (this.pingStopPending) { await this.stopPing(); return; }
    const client = this.client;
    this.reading = true;
    try {
      if (this.pingJob) {
        await this.pollQueuedPing();
        return;
      }
      const c = await this.scanCommand([0], '06000000-7645-5350-3332-2d50524f4253');
      const result = await client.readCharacteristicValue(c);
      if (this.client !== client || !this.pingActive) return;
      let text: string = '';
      for (const byte of new Uint8Array(result.characteristicValue)) text += String.fromCharCode(byte);
      const data = JSON.parse(text) as PingStatus;
      if (this.pingTask !== -1 && this.pingTask !== data.task) throw new Error('任务已变化');
      this.pingTask = data.task;
      this.pingMessage = (data.state === 1 ? '检测中' : data.state === 2 ? '检测完成' : data.state === 3 ? '已停止' : '检测失败 ' + data.error) + ' · 计划 ' + data.total + ' 次，完成 ' + data.sent + ' 次 · ' + (data.ms / 1000).toFixed(1) + ' 秒';
      this.pingStats = '发送 ' + data.sent + ' · 收到 ' + data.received + ' · 丢包 ' + (data.sent ? data.loss + '%' : '待统计') + (data.received ? '\n延迟 min / avg / max：' + this.pingDelay(data.min) + ' / ' + this.pingDelay(data.avg) + ' / ' + this.pingDelay(data.max) : '\n尚无响应（可能禁 Ping 或目标不可达）');
      if (data.state !== 1) { this.endPingPolling(); this.startRefresh(); }
    } catch (err) { if (this.client !== client || !this.pingActive) return; this.pingMessage = '读取失败：' + String(err); this.endPingPolling(); this.startRefresh(); }
    finally {
      this.reading = false;
      if (this.client === client && this.pingActive && this.pingStopPending) await this.stopPing();
    }
  }

  private async pollQueuedPing(): Promise<void> {
    const client = this.client;
    const job = this.pingJob;
    if (!client || !job) return;
    const current = (): boolean => this.client === client && this.pingJob === job;
    const response = await this.unifiedTransport.request(client, current, 0x17, JSON.stringify({ op: 'read', job: job }));
    if (!current()) return;
    if (response.status !== 0) throw new Error('队列结果不可用，状态 ' + response.status);
    const page = JSON.parse(response.payload) as QueuedPing;
    if (page.job !== job || !Number.isInteger(page.state) || page.state < 1 || page.state > 7) throw new Error('队列回执无效');
    const labels: string[] = ['', '等待执行', '检测中', '正在停止', '检测结束', '已取消', '检测失败', '结果已过期'];
    this.pingMessage = labels[page.state] + (page.reason && page.state === 6 ? ' · 错误 ' + page.reason : '');
    if (page.state === 1) {
      const position = page.position || 0;
      if (Number.isInteger(position) && position >= 1 && position <= 4) this.pingMessage += ' · 队列第 ' + position + ' 位';
      if (page.wait === 'hotspot') this.pingMessage += ' · 等待热点关闭';
      else if (page.wait === 'result') this.pingMessage += ' · 等待上一任务释放结果';
      else if (page.wait === 'busy') this.pingMessage += ' · 等待前面的任务结束';
    }
    const result = page.result;
    if (result) {
      this.pingStats = '发送 ' + result.sent + ' · 收到 ' + result.received + ' · 丢包 ' + (result.sent ? result.loss + '%' : '待统计');
      if (result.received) this.pingStats += '\n延迟 min / avg / max：' + this.pingDelay(result.min) + ' / ' + this.pingDelay(result.avg) + ' / ' + this.pingDelay(result.max);
    }
    if (page.state < 4) return;
    try {
      const ack = await this.unifiedTransport.request(client, current, 0x17, JSON.stringify({ op: 'ack', job: job }));
      if (current() && ack.status !== 0) this.pingMessage += ' · 结果释放未确认';
    } catch (err) {
      if (current()) this.pingMessage += ' · 结果释放未确认';
    }
    if (current()) { this.endPingPolling(); this.startRefresh(); }
  }

  private endPingPolling(): void {
    if (this.pingTimer !== -1) clearInterval(this.pingTimer);
    this.pingTimer = -1; this.pingStopPending = false; this.pingActive = false; this.pingJob = 0;
  }

  private pingDelay(ms: number): string {
    return ms < 0 ? '—' : ms === 0 ? '<1 ms' : ms + ' ms';
  }

  private async stopPing(): Promise<void> {
    if (!this.pingActive || !this.client) return;
    if (this.reading) {
      this.pingStopPending = true;
      this.pingMessage = '等待当前蓝牙读取结束后停止';
      return;
    }
    this.pingStopPending = false;
    const client = this.client;
    this.reading = true;
    try {
      const job = this.pingJob;
      if (job && client) {
        const response = await this.unifiedTransport.request(client, () => this.client === client && this.pingJob === job,
          0x17, JSON.stringify({ op: 'cancel', job: job }));
        if (this.client !== client || this.pingJob !== job) return;
        if (response.status !== 0) throw new Error('探针未接受取消请求');
      } else {
        await this.scanCommand([5], '06000000-7645-5350-3332-2d50524f4253');
      }
      if (this.client === client && this.pingActive) this.pingMessage = '正在停止';
    }
    catch (err) { if (this.client === client && this.pingActive) this.pingMessage = '停止失败：' + String(err); }
    finally { this.reading = false; }
  }

  private terminalUuid(): string {
    return this.terminalSsh ? '08000000-7645-5350-3332-2d50524f4253' : '07000000-7645-5350-3332-2d50524f4253';
  }

  private async approveSsh(): Promise<void> {
    if (this.reading || !this.sshAwaitingApproval) return;
    this.reading = true;
    const user: number[] = []; const password: number[] = [];
    try {
      if (!this.sshUser || this.sshUser.length > 64 || this.sshPassword.length > 128 || /[^\x20-\x7e]/.test(this.sshUser + this.sshPassword)) throw new Error('首版支持英文用户名 1–64 字符，密码最多 128 字符');
      for (let i: number = 0; i < this.sshUser.length; i++) user.push(this.sshUser.charCodeAt(i));
      for (let i: number = 0; i < this.sshPassword.length; i++) password.push(this.sshPassword.charCodeAt(i));
      this.sshPassword = '';
      await this.scanCommand([4], this.terminalUuid());
      for (let i: number = 0; i < user.length; i += 17) await this.scanCommand([5, 0, 0, ...user.slice(i, i + 17)], this.terminalUuid());
      for (let i: number = 0; i < password.length; i += 17) await this.scanCommand([5, 1, 0, ...password.slice(i, i + 17)], this.terminalUuid());
      await this.scanCommand([5, 1, 1], this.terminalUuid());
      this.sshAwaitingApproval = false; this.terminalMessage = '已确认指纹，正在登录';
    } catch (err) { this.terminalMessage = '登录提交失败，请断开后重新连接：' + String(err); }
    finally { user.fill(0); password.fill(0); this.sshPassword = ''; this.reading = false; }
  }

  private async beginTerminal(): Promise<void> {
    if (this.reading || this.foregroundBusy()) return;
    this.stopRefresh(); this.reading = true;
    try {
      if (!/^\d{1,5}$/.test(this.terminalPort) || Number(this.terminalPort) < 1 || Number(this.terminalPort) > 65535) throw new Error('端口范围 1–65535');
      const port: number = Number(this.terminalPort);
      this.terminalMessage = '正在连接终端';
      await this.scanCommand([1, ...this.ipBytes(this.terminalTarget), port & 255, port >> 8], this.terminalUuid());
      this.terminalCursor = 0; this.terminalSession = -1; this.terminalRaw = ''; this.terminalOutput = ''; this.terminalInput = ''; this.sshFingerprint = ''; this.sshAwaitingApproval = false;
      this.terminalActive = true; this.terminalConnected = false; this.terminalMessage = '正在连接';
      this.terminalTimer = setInterval(() => this.pollTerminal(), 500);
    } catch (err) { this.terminalMessage = '连接失败：' + String(err); this.startRefresh(); }
    finally { this.reading = false; }
  }

  private async pollTerminal(): Promise<void> {
    if (this.reading || !this.client || !this.terminalActive) return;
    if (this.terminalClosePending) { await this.closeTerminal(); return; }
    const client = this.client;
    this.reading = true;
    try {
      const offset: number = this.terminalCursor;
      const c = await this.scanCommand([0, offset & 255, (offset >>> 8) & 255, (offset >>> 16) & 255, (offset >>> 24) & 255], this.terminalUuid());
      const response = await client.readCharacteristicValue(c);
      if (this.client !== client || !this.terminalActive) return;
      let text: string = '';
      for (const byte of new Uint8Array(response.characteristicValue)) text += String.fromCharCode(byte);
      const data = JSON.parse(text) as TerminalStatus;
      if (this.terminalSession !== -1 && this.terminalSession !== data.session) throw new Error('会话已改变，请重新连接');
      this.terminalSession = data.session;
      if (this.terminalSsh) { this.sshFingerprint = data.fingerprint || ''; this.sshAwaitingApproval = data.state === 6; }
      if (typeof data.hex !== 'string' || !/^(?:[a-f0-9]{2})*$/i.test(data.hex)) throw new Error('终端回显编码无效');
      if (data.lost) {
        const marker = new util.TextEncoder().encodeInto('\n[回显过快，部分旧内容已丢弃]\n');
        for (const byte of marker) this.terminalRaw += String.fromCharCode(byte);
      }
      for (let i: number = 0; i + 1 < data.hex.length; i += 2) this.terminalRaw += String.fromCharCode(parseInt(data.hex.substring(i, i + 2), 16));
      this.terminalRaw = this.terminalRaw.slice(-8192);
      const bytes = new Uint8Array(this.terminalRaw.length);
      for (let i = 0; i < bytes.length; i++) bytes[i] = this.terminalRaw.charCodeAt(i);
      const decoded = util.TextDecoder.create('utf-8').decodeWithStream(bytes);
      this.terminalOutput = decoded.replace(/\x1b\[[0-?]*[ -/]*[@-~]/g, '').replace(/\r\n/g, '\n').replace(/[\x00\x07]/g, '');
      this.terminalCursor = data.next; this.terminalConnected = data.state === 2;
      this.terminalMessage = data.state === 6 ? '请核对主机指纹后登录' : data.state === 7 ? '正在进行 SSH 身份验证' : data.state === 1 ? '正在连接' : data.state === 2 ? '已连接，可发送命令' : data.state === 3 ? '已断开' : data.state === 5 ? '目标已关闭连接' : data.error === 104 ? '连接被目标或中间设备重置' : data.error === 111 ? '目标拒绝连接，请确认 Telnet 已开启' : data.error === 116 ? '连接超时' : '连接失败，错误码 ' + data.error;
      if (data.state !== 1 && data.state !== 2 && data.state !== 6 && data.state !== 7 && data.next >= data.end) { this.endTerminalPolling(); this.startRefresh(); }
    } catch (err) { if (this.client !== client || !this.terminalActive) return; this.terminalMessage = '回显读取失败：' + String(err); this.endTerminalPolling(); this.startRefresh(); }
    finally {
      this.reading = false;
      if (this.terminalClosePending && this.terminalActive && this.client === client) await this.closeTerminal();
    }
  }

  private async sendTerminal(): Promise<void> {
    if (this.reading || !this.terminalConnected || this.terminalClosePending) return;
    this.reading = true;
    try {
      const value: string = this.terminalInput;
      this.terminalInput = '';
      if (value.length > 200 || /[^\x20-\x7e]/.test(value)) throw new Error('首版支持最多 200 个英文、数字或符号');
      const bytes: number[] = [];
      for (let i: number = 0; i < value.length; i++) bytes.push(value.charCodeAt(i));
      bytes.push(13); bytes.push(10);
      for (let i: number = 0; i < bytes.length; i += 19) await this.scanCommand([2, ...bytes.slice(i, i + 19)], this.terminalUuid());
      bytes.fill(0);
    } catch (err) { this.terminalMessage = '发送未完成，请检查回显后再决定是否重试：' + String(err); }
    finally { this.reading = false; }
  }

  private async closeTerminal(): Promise<void> {
    const client = this.client;
    if (!client || !this.terminalActive) return;
    if (this.reading) {
      this.terminalClosePending = true;
      this.terminalMessage = '等待当前蓝牙操作结束后断开';
      return;
    }
    this.terminalClosePending = false;
    this.reading = true;
    try { await this.scanCommand([3], this.terminalUuid()); if (this.client === client) { this.terminalInput = ''; this.terminalMessage = '正在断开'; } }
    catch (err) { if (this.client === client) this.terminalMessage = '断开失败：' + String(err); }
    finally { this.reading = false; }
  }

  private endTerminalPolling(): void {
    if (this.terminalTimer !== -1) clearInterval(this.terminalTimer);
    this.terminalTimer = -1; this.terminalActive = false; this.terminalClosePending = false; this.terminalConnected = false; this.terminalInput = ''; this.sshPassword = ''; this.sshAwaitingApproval = false;
  }

  private async beginHttp(): Promise<void> {
    const client = this.client;
    if (!client || this.reading || this.foregroundBusy()) return;
    const path = this.httpPath;
    const tls = this.httpTls;
    const source: ResultSource = this.captureSource('HTTP', this.httpTarget + ':' + this.httpPort + (tls ? ' HTTPS' : ' HTTP'));
    this.stopRefresh(); this.reading = true;
    try {
      if (!/^\d{1,5}$/.test(this.httpPort) || Number(this.httpPort) < 1 || Number(this.httpPort) > 65535) throw new Error('请输入 1–65535 的端口');
      if (!path.startsWith('/') || path.length > 96 || /[^\x21-\x7e]/.test(path)) throw new Error('路径须以 / 开头，最多 96 个可见 ASCII 字符；中文请使用 URL 编码');
      const uuid: string = '09000000-7645-5350-3332-2d50524f4253';
      const port: number = Number(this.httpPort);
      const ip = this.ipBytes(this.httpTarget);
      await this.scanCommand([1, ...ip, port & 255, port >> 8, tls ? 1 : 0], uuid);
      if (this.client !== client) return;
      const suffix: number[] = [];
      for (let i: number = 1; i < path.length; i++) suffix.push(path.charCodeAt(i));
      for (let i: number = 0; i < suffix.length; i += 19) {
        await this.scanCommand([2, ...suffix.slice(i, i + 19)], uuid);
        if (this.client !== client) return;
      }
      await this.scanCommand([3], uuid);
      if (this.client !== client) return;
      this.recordSource(source);
      this.httpActiveTls = tls;
      this.httpActiveTarget = ip.join('.');
      this.httpActivePort = port;
      this.httpActive = true; this.httpTask = -1; this.httpMessage = '正在探测'; this.httpResult = ''; this.httpIdentityText = '';
      this.httpTimer = setInterval(() => this.pollHttp(), 1000);
    } catch (err) { if (this.client !== client) return; this.httpMessage = '探测启动失败：' + String(err); this.startRefresh(); }
    finally { if (this.client === client) this.reading = false; }
  }

  private async pollHttp(): Promise<void> {
    if (this.reading || !this.client || !this.httpActive) return;
    if (this.httpStopPending) { await this.stopHttp(); return; }
    const client = this.client;
    this.reading = true;
    try {
      const c = await this.scanCommand([0], '09000000-7645-5350-3332-2d50524f4253');
      if (this.client !== client || !this.httpActive) return;
      const response = await client.readCharacteristicValue(c);
      if (this.client !== client || !this.httpActive) return;
      const text: string = util.TextDecoder.create('utf-8').decodeWithStream(new Uint8Array(response.characteristicValue));
      const data = JSON.parse(text) as HttpStatus;
      if (!data || !Number.isInteger(data.task) || data.task < 0 || data.task > 4294967295 ||
        !Number.isInteger(data.state) || data.state < 1 || data.state > 4 ||
        !Number.isFinite(data.ms) || data.ms < 0 ||
        (data.title !== undefined && typeof data.title !== 'string') ||
        (data.server !== undefined && typeof data.server !== 'string')) {
        throw new Error('HTTP 回执数据无效');
      }
      if ((data.target !== undefined && data.target !== this.httpActiveTarget) ||
        (data.port !== undefined && data.port !== this.httpActivePort) ||
        (data.tls !== undefined && data.tls !== this.httpActiveTls)) {
        throw new Error('HTTP 回执目标不一致，请重新探测');
      }
      if (this.httpTask !== -1 && this.httpTask !== data.task) throw new Error('任务已改变，请重新探测');
      this.httpTask = data.task;
      this.httpMessage = (data.state === 1 ? '探测中' : data.state === 2 ? '探测完成' : data.state === 3 ? '已取消' : '探测失败，错误码 ' + data.error) + ' · ' + (data.ms / 1000).toFixed(1) + ' 秒';
      if (data.state !== 1) {
        const usableIdentity = data.state === 2 && Number.isInteger(data.status) && data.status >= 100 && data.status <= 599;
        this.httpIdentityText = usableIdentity ? (data.title || '') + ' ' + (data.server || '') : '';
        this.httpResult = 'HTTP 状态码：' + (data.status || '未获取') + '\n标题：' + (data.title || '未获取') + '\nServer：' + (data.server || '未提供') + (data.location ? '\n重定向地址：' + data.location : '') + (data.truncated ? '\n仅分析页面前 4KB' : '') + (data.details_limited ? '\n蓝牙回执容量有限，部分响应明细已省略。' : '') + (data.state === 4 && this.httpActiveTls ? '\nHTTPS 失败也可能由证书不受信任或证书名称与 IP 不符引起。' : '');
        this.endHttpPolling();
        this.startRefresh();
      }
    } catch (err) {
      if (this.client === client && this.httpActive) {
        this.httpMessage = '读取失败：' + String(err); this.endHttpPolling(); this.startRefresh();
      }
    } finally {
      if (this.client === client) this.reading = false;
      if (this.httpStopPending && this.httpActive && this.client === client) await this.stopHttp();
    }
  }

  private endHttpPolling(): void {
    if (this.httpTimer !== -1) clearInterval(this.httpTimer);
    this.httpTimer = -1; this.httpActive = false; this.httpStopPending = false;
  }

  private async stopHttp(): Promise<void> {
    const client = this.client;
    if (!client || !this.httpActive) return;
    if (this.reading) {
      this.httpStopPending = true;
      this.httpMessage = '等待当前蓝牙读取结束后停止';
      return;
    }
    this.httpStopPending = false;
    this.reading = true;
    try { await this.scanCommand([4], '09000000-7645-5350-3332-2d50524f4253'); if (this.client === client) this.httpMessage = '正在取消，等待当前网络操作结束'; }
    catch (err) { if (this.client === client) this.httpMessage = '取消失败：' + String(err); }
    finally { if (this.client === client) this.reading = false; }
  }

  private async beginNetworkTool(kind: number): Promise<void> {
    const client = this.client;
    if (!client || this.reading || this.foregroundBusy()) return;
    const source: ResultSource = this.captureSource('网络工具', (kind === 2 ? 'WOL ' + this.wolMac : (kind === 1 ? 'PTR ' : kind === 4 ? 'NetBIOS ' : 'NTP ') + this.networkToolIp));
    this.stopRefresh(); this.reading = true; this.networkToolIo = true;
    try {
      let target: number[] = [];
      if (kind === 2) {
        target = parseUnicastMac(this.wolMac);
      } else target = this.ipBytes(this.networkToolIp);
      await this.scanCommand([1, kind, ...target], '0b000000-7645-5350-3332-2d50524f4253');
      if (this.client !== client) return;
      this.recordSource(source);
      this.networkToolActive = true; this.networkToolTask = -1; this.networkToolKind = kind; this.networkToolMessage = '正在执行'; this.networkToolResult = '';
      this.networkToolTimer = setInterval(() => this.pollNetworkTool(), 500);
    } catch (err) { if (this.client !== client) return; this.networkToolMessage = '启动失败：' + String(err); this.startRefresh(); }
    finally { if (this.client === client) { this.reading = false; this.networkToolIo = false; } }
  }

  private async pollNetworkTool(): Promise<void> {
    if (this.reading || !this.client || !this.networkToolActive) return;
    if (this.networkToolStopPending) { await this.stopNetworkTool(); return; }
    const client = this.client;
    this.reading = true; this.networkToolIo = true;
    try {
      const c = await this.scanCommand([0], '0b000000-7645-5350-3332-2d50524f4253');
      if (this.client !== client || !this.networkToolActive) return;
      const response = await client.readCharacteristicValue(c);
      if (this.client !== client || !this.networkToolActive) return;
      const text: string = util.TextDecoder.create('utf-8').decodeWithStream(new Uint8Array(response.characteristicValue));
      const data = JSON.parse(text) as NetworkToolStatus;
      if (!data || data.kind !== this.networkToolKind ||
        !Number.isInteger(data.task) || data.task < 0 || data.task > 4294967295 ||
        !Number.isInteger(data.state) || data.state < 1 || data.state > 4 ||
        !Number.isFinite(data.ms) || data.ms < 0) {
        throw new Error('网络工具回执无效');
      }
      if (this.networkToolTask !== -1 && this.networkToolTask !== data.task) throw new Error('任务已变化');
      this.networkToolTask = data.task;
      const label: string = data.kind === 1 ? '主机名反查' : data.kind === 2 ? 'Wake-on-LAN' : data.kind === 4 ? 'NetBIOS 名称查询' : 'NTP 查询';
      this.networkToolMessage = label + ' · ' + (data.state === 1 ? '执行中' : data.state === 2 ? '完成' : data.state === 3 ? '已取消' : '失败，错误码 ' + data.error) + ' · ' + (data.ms / 1000).toFixed(1) + ' 秒';
      if (data.state !== 1) {
        if (data.state === 2 && data.kind === 3) {
          const timestamp = data.timestamp;
          const stratum = data.stratum;
          if (timestamp === undefined || !Number.isInteger(timestamp) || timestamp < 0 || timestamp > 4294967295 ||
            stratum === undefined || !Number.isInteger(stratum) || stratum < 1 || stratum > 15) {
            this.networkToolMessage = 'NTP 查询 · 响应数据无效';
            this.networkToolResult = '未得到有效的服务器时间或层级。';
          } else {
            this.networkToolResult = 'NTP 响应时间（UTC）：' + new Date(timestamp * 1000).toISOString() +
              '\n层级：' + stratum + ' · 已校验响应来源和请求标识。';
          }
        } else if (data.state === 2) {
          this.networkToolResult = data.kind === 2 ? '魔术包已发送到当前子网广播地址，不能据此确认设备已唤醒。' : data.kind === 1 ? data.value === 'No PTR record' ? 'DNS 未提供 PTR 记录；这不代表设备离线。' : 'DNS PTR 主机名：' + (data.value || '未提供') : data.value === 'No unique active name' ? '目标已响应，未提供活动的唯一工作站或服务器名称。' : 'NetBIOS 名称：' + (data.value || '未提供');
        } else this.networkToolResult = '未得到有效结果。检查目标服务、网口连接以及防火墙；超时不等于目标离线。';
        this.endNetworkToolPolling();
        this.startRefresh();
      }
    } catch (err) { if (this.client !== client || !this.networkToolActive) return; this.networkToolMessage = '读取失败：' + String(err); this.endNetworkToolPolling(); this.startRefresh(); }
    finally {
      if (this.client === client) { this.reading = false; this.networkToolIo = false; }
      if (this.networkToolStopPending && this.networkToolActive && this.client === client) await this.stopNetworkTool();
    }
  }

  private endNetworkToolPolling(): void {
    if (this.networkToolTimer !== -1) clearInterval(this.networkToolTimer);
    this.networkToolTimer = -1; this.networkToolActive = false; this.networkToolStopPending = false;
  }

  private async stopNetworkTool(): Promise<void> {
    const client = this.client;
    if (!client || !this.networkToolActive) return;
    if (this.reading) {
      this.networkToolStopPending = true;
      this.networkToolMessage = '等待当前蓝牙读取结束后停止';
      return;
    }
    this.networkToolStopPending = false;
    this.reading = true; this.networkToolIo = true;
    try { await this.scanCommand([2], '0b000000-7645-5350-3332-2d50524f4253'); if (this.client === client) this.networkToolMessage = '正在取消'; }
    catch (err) { if (this.client === client) this.networkToolMessage = '取消失败：' + String(err); }
    finally { if (this.client === client) { this.reading = false; this.networkToolIo = false; } }
  }

  private credentialAlias(ssh: boolean): string {
    const target = this.ipBytes(ssh ? this.terminalTarget : this.snmpTarget).join('.');
    if (ssh) {
      if (!this.sshAwaitingApproval || !this.sshFingerprint) throw new Error('请先连接 SSH 并核对主机指纹');
      return 'TraceLan:ssh:' + target + ':' + this.terminalPort + ':' + this.sshFingerprint;
    }
    if (!this.bluetoothConnected || !this.networkIdentity || this.link !== '已获取地址') throw new Error('请先连接并读取网络状态');
    return 'TraceLan:snmp:' + this.networkIdentity + ':' + target;
  }

  private async manageCredential(ssh: boolean, operation: string): Promise<void> {
    if (this.credentialBusy || (!ssh && this.foregroundBusy())) return;
    this.credentialBusy = true;
    let message: string;
    try {
      const alias = this.credentialAlias(ssh);
      if (operation === 'save') {
        if (ssh && (!this.sshUser || !this.sshPassword || this.sshUser.length > 64 || this.sshPassword.length > 128)) {
          throw new Error('请输入有效的 SSH 用户名和密码');
        }
        if (!ssh && (!this.snmpCommunity || this.snmpCommunity.length > 64)) throw new Error('请输入有效的 SNMP 团体字');
        await saveCredential(alias, ssh ? JSON.stringify([this.sshUser, this.sshPassword]) : this.snmpCommunity);
        message = '已保存至系统密钥库';
      } else if (operation === 'read') {
        const value = await readCredential(alias);
        if (alias !== this.credentialAlias(ssh)) throw new Error('目标已变化，请重新读取');
        if (ssh) {
          const fields = JSON.parse(value) as string[];
          if (fields.length !== 2) throw new Error('已保存的 SSH 凭据无效');
          this.sshUser = fields[0];
          this.sshPassword = fields[1];
        } else {
          this.snmpCommunity = value;
        }
        message = '已填入，请确认后使用';
      } else {
        await removeCredential(alias);
        if (alias === this.credentialAlias(ssh)) {
          if (ssh) this.sshPassword = '';
          else this.snmpCommunity = '';
        }
        message = '已从系统密钥库删除';
      }
    } catch (err) {
      message = '密钥库操作未完成，请检查目标、已保存的凭据及手机锁屏设置';
    } finally {
      this.credentialBusy = false;
    }
    if (ssh) this.sshVaultMessage = message;
    else this.snmpVaultMessage = message;
  }

  private confirmNetwork(dhcp: boolean): void {
    const client = this.client;
    const access = this.accessGeneration;
    if (!client || this.reading || this.foregroundBusy()) return;
    try {
      const fields = [this.staticIp, this.staticMask, this.staticGateway, this.staticDns];
      if (!dhcp) {
        const ip = this.ipBytes(this.staticIp);
        const mask = this.ipBytes(this.staticMask);
        const subnet = subnetInfo(ip.join('.'), mask.join('.'));
        if (subnet.prefix < 1 || subnet.prefix > 30) throw new Error('静态配置支持 /1–/30 的普通子网');
        this.checkStaticHost(ip, subnet.network, subnet.broadcast, '静态 IP');
        if (this.staticGateway) {
          const gw = this.ipBytes(this.staticGateway);
          if (gw.join('.') !== '0.0.0.0') {
            this.checkStaticHost(gw, subnet.network, subnet.broadcast, '网关');
            if (gw.join('.') === ip.join('.')) throw new Error('网关不能与静态 IP 相同');
            if (subnetInfo(gw.join('.'), mask.join('.')).network !== subnet.network) {
              throw new Error('网关应与静态 IP 同网段（' + subnet.network + '/' + subnet.prefix + '），无需网关时可留空');
            }
          }
        }
        if (this.staticDns) {
          const dns = this.ipBytes(this.staticDns);
          if (dns.join('.') !== '0.0.0.0') this.checkStaticHost(dns, '', '', 'DNS');
        }
      }
      this.getUIContext().showAlertDialog({
        title: dhcp ? '恢复 DHCP' : '确认静态网络参数',
        message: dhcp ? '将清除已保存的静态模式并重新获取地址。即使网线未插，也可恢复 DHCP。' : 'IP：' + this.staticIp + '\n掩码：' + this.staticMask + '\n网关：' + (this.staticGateway || '未指定') + '\nDNS：' + (this.staticDns || '未指定') + '\n将先检查地址冲突，再应用并保存。未发现 ARP 应答并不能保证无冲突；请仅使用现场确认可用的地址。',
        primaryButton: { value: '取消', action: () => {} },
        secondaryButton: { value: dhcp ? '恢复 DHCP' : '确认应用并保存', action: () => { if (this.client !== client) return;
          if (!dhcp && this.accessGeneration !== access) {
            this.configMessage = '接入已变化，请重新核对静态地址后再确认。';
            return;
          }
          if (!dhcp && (fields[0] !== this.staticIp || fields[1] !== this.staticMask ||
            fields[2] !== this.staticGateway || fields[3] !== this.staticDns)) {
            this.configMessage = '参数已变化，请重新确认静态网络参数。';
            return;
          }
          this.applyNetwork(dhcp); } }
      });
    } catch (err) { this.configMessage = '参数错误：' + String(err); }
  }

  private checkStaticHost(bytes: number[], network: string, broadcast: string, label: string): void {
    if (bytes[0] === 0 || bytes[0] === 127 || bytes[0] >= 224) throw new Error(label + ' 必须是可用的单播地址');
    if (bytes.join('.') === network || bytes.join('.') === broadcast) throw new Error(label + ' 不能使用网络地址或广播地址');
  }

  private async applyNetwork(dhcp: boolean): Promise<void> {
    const client = this.client;
    if (!client || this.reading || this.foregroundBusy()) return;
    this.stopRefresh(); this.configIo = true; this.reading = true;
    try {
      this.followDhcp = false;
      this.addressSummary = '配置操作中，等待探针重新确认';
      const bytes: number[] = dhcp ? [2] : [1, ...this.ipBytes(this.staticIp), ...this.ipBytes(this.staticMask), ...this.ipBytes(this.staticGateway || '0.0.0.0'), ...this.ipBytes(this.staticDns || '0.0.0.0')];
      this.configDhcp = dhcp;
      this.configUnified = this.setIpSupported;
      this.configTask = -1;
      if (this.configUnified) {
        const body = dhcp ? JSON.stringify({ mode: 'dhcp' }) : JSON.stringify({ mode: 'static',
          link_generation: this.guardIp ? this.ethernetGeneration : undefined,
          ip: bytes.slice(1,5).join('.'), mask: bytes.slice(5,9).join('.'),
          gw: bytes.slice(9,13).join('.'), dns: bytes.slice(13,17).join('.') });
        const accepted = await this.requestConfig(body);
        if (this.client !== client) return;
        this.configActive = true;
        this.showConfigResult(accepted);
        if (!this.configActive) return;
      } else {
        await this.scanCommand(bytes, '0c000000-7645-5350-3332-2d50524f4253');
      }
      if (this.client !== client) return;
      if (!this.configUnified) {
        this.configActive = true; this.configChecking = !dhcp;
        this.configMessage = dhcp ? '正在恢复 DHCP' : '正在检查地址冲突';
      }
      this.configTimer = setInterval(() => this.pollConfig(), 500);
    } catch (err) { if (this.client !== client) return; this.configMessage = '配置请求失败：' + String(err); this.startRefresh(); }
    finally { if (this.client === client) { this.configIo = false; this.reading = false; } }
  }

  private async requestConfig(body: string): Promise<ConfigStatus> {
    const client = this.client;
    if (!client) throw new Error('蓝牙未连接');
    const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x03, body);
    if (this.client !== client) throw new Error('蓝牙会话已变化');
    if (reply.status === 1 && reply.payload === '{"error":"link_changed"}') {
      throw new Error('网线连接已变化，未写入静态地址，请刷新总览后重新确认');
    }
    if (reply.status === 5 && reply.payload === '{"error":"task_start_failed"}') {
      throw new Error('探针资源不足，配置任务未启动，原配置已保留。请稍后重试。');
    }
    if (reply.status !== 0) throw new Error(reply.status === 3 ? '探针忙，请关闭热点或等待任务结束' :
      reply.status === 1 ? '配置参数无效或任务已变化' : '探针返回状态 ' + reply.status);
    const data = JSON.parse(reply.payload) as ConfigStatus;
    if (!Number.isInteger(data.task) || data.task < 0 || data.task > 4294967295 ||
      !Number.isInteger(data.state) || data.state < 1 || data.state > 6 || typeof data.static !== 'boolean' ||
      (data.state === 2 && data.static === this.configDhcp) ||
      (data.state === 4 && (this.configDhcp || typeof data.conflict !== 'string' || !/^([0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}$/.test(data.conflict))) ||
      (data.state === 6 && !Number.isInteger(data.error)) ||
      (this.configTask !== -1 && this.configTask !== data.task)) throw new Error('配置回执异常，请在总览核实地址');
    return data;
  }

  private async pollConfig(): Promise<void> {
    if (this.reading || !this.client || !this.configActive) return;
    const client = this.client;
    this.configIo = true; this.reading = true;
    try {
      let data: ConfigStatus;
      if (this.configUnified) {
        data = await this.requestConfig(JSON.stringify({ mode: 'read', task: this.configTask }));
      } else {
        const c = await this.scanCommand([0], '0c000000-7645-5350-3332-2d50524f4253');
        if (this.client !== client || !this.configActive) return;
        const result = await client.readCharacteristicValue(c);
        data = JSON.parse(util.TextDecoder.create('utf-8').decodeWithStream(new Uint8Array(result.characteristicValue))) as ConfigStatus;
      }
      if (this.client !== client || !this.configActive) return;
      if (this.configTask !== -1 && this.configTask !== data.task) throw new Error('配置任务已变化');
      this.showConfigResult(data);
    } catch (err) { if (this.client !== client || !this.configActive) return; this.configMessage = '配置状态读取失败：' + String(err) + '；请重新连接后检查当前地址模式。'; this.endConfigPolling(); this.startRefresh(); }
    finally {
      if (this.client === client) { this.configIo = false; this.reading = false; }
      if (this.configCancelPending && this.configChecking && this.client === client) await this.cancelConfig();
    }
  }

  private showConfigResult(data: ConfigStatus): void {
    this.configTask = data.task; this.configChecking = !this.configDhcp && data.state === 1;
    if (!this.configChecking) this.configCancelPending = false;
    let recovery = data.rollback === 1 ? '原配置已恢复。' :
      data.rollback === 2 ? '原配置恢复失败，错误码 ' + data.rollback_error + '。请在总览确认当前地址。' :
      data.rollback === 0 ? '操作在更改接口前结束。' : '请在总览确认当前地址。';
    // ESP_ERR_INVALID_STATE can also indicate unavailable rollback prerequisites.
    if (!this.configDhcp && data.state === 6 && data.rollback === 0 && data.error === 0x103) {
      recovery += '请检查网线和总览中的以太网状态，再重试。';
    }
    if (data.rollback === 2 && Number.isInteger(data.interface_error) && Number.isInteger(data.storage_error) &&
      (data.interface_error !== 0 || data.storage_error !== 0)) {
      recovery = data.interface_error === 0 ? '当前网口已恢复。' :
        '网口恢复失败，错误码 ' + data.interface_error + '。请在总览核对当前地址。';
      if (data.storage_error !== 0) {
        recovery += '无法确认保存的配置，错误码 ' + data.storage_error + '。重启后地址可能变化，请重新保存并核对。';
      }
    }
    this.followDhcp = data.state === 2 && data.static === false;
    this.configMessage = data.state === 1 ? (this.configDhcp ? '正在恢复 DHCP' : '正在检查候选地址') : data.state === 5 ? '正在应用并保存参数' : data.state === 2 ? (data.static ? '静态配置已保存；未发现冲突不代表绝对无冲突。' : '已恢复 DHCP，正在等待地址。') : data.state === 3 ? '配置已取消' : data.state === 4 ? '发现地址冲突，未修改配置。应答 MAC：' + data.conflict : '配置失败，错误码 ' + data.error + '。' + recovery;
    if (data.state !== 1 && data.state !== 5) { this.endConfigPolling(); this.connectionRecorded = false; this.startRefresh(); }
  }

  private endConfigPolling(): void {
    if (this.configTimer !== -1) clearInterval(this.configTimer);
    this.configTimer = -1; this.configActive = false; this.configChecking = false; this.configCancelPending = false;
  }

  private async cancelConfig(): Promise<void> {
    const client = this.client;
    if (!client || !this.configActive || !this.configChecking) return;
    if (this.reading) {
      this.configCancelPending = true;
      this.configMessage = '等待当前蓝牙读取结束后取消预检查';
      return;
    }
    this.configCancelPending = false;
    this.configIo = true; this.reading = true;
    try {
      if (this.configUnified) {
        const result = await this.requestConfig(JSON.stringify({ mode: 'cancel', task: this.configTask }));
        if (this.client !== client || !this.configActive) return;
        this.showConfigResult(result);
        if (!this.configChecking) return;
      } else await this.scanCommand([3], '0c000000-7645-5350-3332-2d50524f4253');
      if (this.client === client) this.configMessage = '正在取消预检查';
    }
    catch (err) { if (this.client === client) this.configMessage = '取消失败：' + String(err); }
    finally { if (this.client === client) { this.configIo = false; this.reading = false; } }
  }

  private async beginSnmp(walk: boolean, interfaceRoot: string = '', batch: boolean = false, snooping?: SnoopingRead): Promise<void> {
    const client = this.client;
    if (!client || this.reading || this.foregroundBusy()) return;
    const source: ResultSource = this.captureSource('SNMP', snooping?.ip ?? this.snmpTarget);
    this.stopRefresh(); this.reading = true; this.snmpIo = true;
    const secret: number[] = []; let configured: boolean = false;
    const uuid: string = '0d000000-7645-5350-3332-2d50524f4253';
    try {
      const address = this.ipBytes(snooping?.ip ?? this.snmpTarget);
      if (!batch && (!this.snmpCommunity || this.snmpCommunity.length > 64 || /[^\x20-\x7e]/.test(this.snmpCommunity))) throw new Error('团体字须为 1–64 个英文、数字或符号');
      const oids: string[] = (snooping ? [snooping.statusOid, snooping.counterOid].filter(v => v.length > 0).join(',') : this.snmpOids).trim().split(/[,，\s]+/).filter(v => v.length > 0);
      if (!oids.length || oids.length > 8 || (walk && oids.length !== 1)) throw new Error(walk ? 'WALK 只能指定一个根 OID' : 'GET 支持 1–8 个 OID');
      for (const oid of oids) {
        const arcs: string[] = oid.split('.');
        if (oid.length > 191 || arcs.length < 2 || arcs.length > 32 || arcs.some(v => !/^\d+$/.test(v) || Number(v) > 4294967295) || Number(arcs[0]) > 2 || (Number(arcs[0]) < 2 && Number(arcs[1]) > 39)) throw new Error('OID 格式无效：' + oid);
      }
      if (batch) {
        for (const byte of this.interfaceBatchSecret) secret.push(byte);
      } else {
        for (let i: number = 0; i < this.snmpCommunity.length; i++) secret.push(this.snmpCommunity.charCodeAt(i));
      }
      this.snmpCommunity = '';
      await this.scanCommand([1, ...address, walk ? 1 : 0], uuid);
      if (this.client !== client) return;
      configured = true;
      for (let i: number = 0; i < secret.length; i += 19) {
        await this.scanCommand([2, ...secret.slice(i, i + 19)], uuid);
        if (this.client !== client) return;
      }
      const text: string = oids.join(','); const bytes: number[] = [];
      for (let i: number = 0; i < text.length; i++) bytes.push(text.charCodeAt(i));
      for (let i: number = 0; i < bytes.length; i += 19) {
        await this.scanCommand([3, ...bytes.slice(i, i + 19)], uuid);
        if (this.client !== client) return;
      }
      await this.scanCommand([4], uuid);
      if (this.client !== client) return;
      this.snmpActiveTarget = address.join('.');
      this.recordSource(source);
      this.activeWalkRoot = interfaceRoot;
      if (interfaceRoot) {
        const scope: string = source.network + '/' + address.join('.');
        if (scope !== this.interfaceWalkScope) this.clearInterfaceWalk();
        this.interfaceWalkScope = scope;
        this.interfaceGeneration = source.accessGeneration ?? -1;
      } else {
        this.clearInterfaceWalk();
      }
      this.activeSnooping = snooping;
      this.snmpRows = []; this.snmpCursor = this.snmpPart = 0; this.snmpTask = -1; this.snmpPendingRow = undefined; this.snmpActive = true;
      this.snmpMessage = walk ? 'WALK 已启动' : 'GET 已启动'; this.snmpTimer = setInterval(() => this.pollSnmp(), 500);
    } catch (err) {
      if (this.client !== client) return;
      this.snmpMessage = 'SNMP 启动失败：' + String(err);
      if (configured) { try { await this.scanCommand([5], uuid); } catch (cleanupError) { if (this.client !== client) return; this.snmpMessage += '；板端清理未确认，请断开蓝牙'; } }
      if (this.client === client) this.startRefresh();
    } finally {
      secret.fill(0);
      if (this.client === client) { this.snmpCommunity = ''; this.reading = false; this.snmpIo = false; }
    }
  }

  private async pollSnmp(): Promise<void> {
    if (this.reading || !this.client || !this.snmpActive) return;
    if (this.snmpStopPending) { await this.stopSnmp(); return; }
    this.reading = true; this.snmpIo = true;
    let advance: boolean = false;
    const client = this.client;
    try {
      const c = await this.scanCommand([6, this.snmpCursor, this.snmpPart], '0d000000-7645-5350-3332-2d50524f4253');
      if (this.client !== client || !this.snmpActive) return;
      const response = await client.readCharacteristicValue(c);
      if (this.client !== client || !this.snmpActive) return;
      const data = JSON.parse(util.TextDecoder.create('utf-8').decodeWithStream(new Uint8Array(response.characteristicValue))) as SnmpPage;
      if (data.target !== undefined && data.target !== this.snmpActiveTarget) {
        throw new Error('SNMP 回执目标不一致');
      }
      if (this.snmpTask !== -1 && this.snmpTask !== data.task) throw new Error('SNMP 任务已改变');
      this.snmpTask = data.task;
      if (data.network_changed === true && data.state === 4 && data.count === 0) {
        this.snmpRows = [];
        this.clearInterfaceWalk();
        this.endInterfaceBatch();
        this.snmpMessage = '以太网接入已变化，请重新查询';
        this.endSnmpPolling();
        this.startRefresh();
        return;
      }
      if (!Number.isInteger(data.count) || data.count < this.snmpCursor || data.count > 64 ||
        !Number.isInteger(data.state) || data.state < 1 || data.state > 4) throw new Error('SNMP 分页状态无效');
      if (data.oid) {
        const more = data.next === this.snmpCursor && data.part === this.snmpPart + 1;
        const complete = data.next === this.snmpCursor + 1 && data.part === 0;
        if ((!more && !complete) || this.snmpCursor >= data.count ||
          typeof data.value !== 'string' || data.value.length > 80 ||
          (more && data.value.length !== 80) || !Number.isInteger(data.type) ||
          typeof data.hex !== 'boolean' || typeof data.truncated !== 'boolean' ||
          (data.hex && !/^(?:[0-9a-f]{2})*$/i.test(data.value))) throw new Error('SNMP 分片无效');
        let row = this.snmpPendingRow;
        if (!row) {
          row = { oid: data.oid, value: '', type: data.type ?? 0, hex: data.hex, truncated: data.truncated };
        }
        if (row.oid !== data.oid || row.type !== data.type || row.hex !== data.hex ||
          row.truncated !== data.truncated || row.value.length + data.value.length > 255) {
          throw new Error('SNMP 分片与当前结果不一致');
        }
        row.value += data.value;
        this.snmpPendingRow = row;
        if (complete) {
          this.snmpRows = this.snmpRows.concat([row]); this.snmpPendingRow = undefined;
          if (!this.activeWalkRoot) this.interfaceRows = interfaceStatuses(this.snmpRows.map((item: SnmpRow): InterfaceDatum => {
            return { oid: item.oid, value: this.snmpValueText(item), type: item.type, truncated: item.truncated };
          }));
        }
      } else if (this.snmpPendingRow || data.next !== this.snmpCursor || data.part !== 0 ||
        data.count !== this.snmpCursor) {
        throw new Error('SNMP 分片缺失');
      }
      this.snmpCursor = data.next; this.snmpPart = data.part;
      this.snmpMessage = (data.state === 1 ? '查询中' : data.state === 2 ? '查询结束' : data.state === 3 ? '已取消' : data.agent_error ? '代理报告错误 ' + data.agent_error : '查询失败，错误码 ' + data.error) + ' · ' + data.count + ' 条 · ' + (data.ms / 1000).toFixed(1) + ' 秒' + (data.limited ? ' · 已达到结果或时长上限，结果不完整' : '');
      if (data.state !== 1 && this.snmpCursor >= data.count) {
        const snooping = this.activeSnooping;
        if (snooping && snooping.origin === this.dhcpOrigin && snooping.generation === this.accessGeneration) {
          this.snoopingResult = this.formatSnooping(snooping, data.state === 2 && !data.error && !data.agent_error ? this.snmpRows : []);
        }

        if (this.activeWalkRoot && data.state === 2 && !data.error && !data.agent_error) this.mergeInterfaceWalk(data.limited);
        if (this.interfaceBatchClient) {
          this.interfaceBatchLimited = this.interfaceBatchLimited || data.limited;
          advance = data.state === 2 && !data.error && !data.agent_error && this.interfaceBatchNext < (this.vlanBridgeBatch ? 4 : this.bridgeBatch ? 3 : 5);
          if (!advance) {
            if (data.state === 2 && !data.error && !data.agent_error) {
              this.snmpMessage = this.interfaceBatchLimited ? '查询结束，部分结果达到上限' : this.bridgeBatch ? '桥端口映射查询结束' : '五项接口指标查询结束';
            }
            this.endInterfaceBatch();
          }
        }
        if (this.snmpStopPending && data.state === 2) this.snmpMessage = '已停止后续查询，当前查询已结束';
        this.endSnmpPolling();
        if (!advance) this.startRefresh();
      }
    } catch (err) { if (this.client !== client || !this.snmpActive) return; this.endInterfaceBatch(); this.snmpMessage = 'SNMP 结果读取失败：' + String(err); this.endSnmpPolling(); this.startRefresh(); }
    finally { if (this.client === client) { this.reading = false; this.snmpIo = false; } }
    if (this.client !== client) return;
    if (this.snmpStopPending && this.snmpActive) await this.stopSnmp();
    else if (advance) await this.advanceInterfaceBatch();
  }

  private updateSnmpTarget(target: string): void {
    if (target === this.snmpTarget) return;
    this.clearInterfaceWalk();
    this.bridgePort = '';
    this.interfaceIndex = '';
    this.snmpTarget = target;
  }

  private updateBridgeMac(mac: string): void {
    if (this.wolMac.trim().toUpperCase() !== mac.trim().toUpperCase()) {
      this.bridgePort = '';
      this.interfaceIndex = '';
    }
    this.wolMac = mac;
  }

  private updateBridgePort(port: string): void {
    if (this.bridgePort.trim() !== port.trim()) this.interfaceIndex = '';
    this.bridgePort = port;
  }

  private canReuseSnmpResult(oid: string = ''): boolean {
    const age = Date.now() - this.lastRead;
    if (!this.bluetoothConnected || this.foregroundBusy() || this.leaseReadPending ||
      this.link !== '已获取地址' || !this.lastRead || age < 0 || age > 15000) return false;
    const network = this.ip + '/' + this.subnetMask + ' gw=' + this.gateway;
    if (oid && this.wolMac.trim()) {
      try {
        if (oid.startsWith('1.3.6.1.2.1.17.4.3.1.2.')) {
          if (!bridgeMacQuery(this.wolMac.trim()).split(',').includes(oid)) return false;
        } else if (oid.startsWith('1.3.6.1.2.1.17.1.4.1.2.') &&
          bridgeIndexQuery(this.bridgePort.trim()) !== oid) return false;
      } catch (err) { return false; }
    }
    return this.resultSources.some((source: ResultSource): boolean =>
      source.tool === 'SNMP' && source.target === this.snmpTarget && source.network === network &&
      source.accessGeneration === this.accessGeneration);
  }

  private async queryBridge(mapping: boolean): Promise<void> {
    if (this.reading || this.foregroundBusy()) return;
    try {
      this.snmpOids = mapping ? bridgeIndexQuery(this.bridgePort.trim()) : bridgeMacQuery(this.wolMac.trim());
      await this.beginSnmp(false);
    } catch (err) { this.snmpMessage = String(err); }
  }

  private async queryInterface(errors: boolean = false, highCapacity: boolean = false): Promise<void> {
    if (this.reading || this.foregroundBusy()) return;
    try { this.snmpOids = interfaceQuery(this.interfaceIndex.trim(), errors, highCapacity); await this.beginSnmp(false); }
    catch (err) { this.snmpMessage = String(err); }
  }

  private async walkInterfaces(): Promise<void> {
    if (this.reading || this.foregroundBusy()) return;
    this.snmpOids = interfaceWalkRoot(this.interfaceWalkMetric);
    await this.beginSnmp(true, this.snmpOids);
  }

  private endInterfaceBatch(): void {
    this.interfaceBatchSecret.fill(0);
    this.interfaceBatchSecret = [];
    this.interfaceBatchClient = undefined;
    this.interfaceBatchTarget = '';
    this.bridgeBatch = false;
    this.vlanBridgeBatch = false;
  }

  private async beginInterfaceBatch(bridge: boolean = false, vlan: boolean = false): Promise<void> {
    if (this.reading || this.foregroundBusy() || !this.client) return;
    if (!this.snmpCommunity || this.snmpCommunity.length > 64 || /[^\x20-\x7e]/.test(this.snmpCommunity)) {
      this.snmpMessage = '请输入 1–64 个英文、数字或符号的只读团体字';
      return;
    }
    this.clearInterfaceWalk();
    this.interfaceBatchClient = this.client;
    this.interfaceBatchTarget = this.snmpTarget;
    this.interfaceBatchNext = 0;
    this.bridgeBatch = bridge;
    this.vlanBridgeBatch = vlan;
    this.interfaceBatchLimited = false;
    for (let i: number = 0; i < this.snmpCommunity.length; i++) this.interfaceBatchSecret.push(this.snmpCommunity.charCodeAt(i));
    this.snmpCommunity = '';
    await this.advanceInterfaceBatch();
  }

  private async advanceInterfaceBatch(): Promise<void> {
    if (!this.interfaceBatchClient || this.client !== this.interfaceBatchClient || this.snmpTarget !== this.interfaceBatchTarget) {
      this.endInterfaceBatch(); this.startRefresh(); return;
    }
    const column = this.interfaceBatchNext++;
    const root = this.vlanBridgeBatch ? vlanBridgeRoot(column) : this.bridgeBatch ? bridgeWalkRoot(column) : interfaceWalkRoot(column);
    this.snmpOids = root;
    await this.beginSnmp(true, root, true);
    if (!this.snmpActive) this.endInterfaceBatch();
    else this.snmpMessage = this.bridgeBatch ? '正在读取桥端口映射 ' + this.interfaceBatchNext + (this.vlanBridgeBatch ? '/4' : '/3') :
      '正在读取接口指标 ' + this.interfaceBatchNext + '/5';
  }

  private clearInterfaceWalk(): void {
    this.interfaceWalkHistory.clear();
    this.bridgeRows = [];
    this.vlanBridgeRows = [];
    this.interfaceWalkTimes.clear();
    this.interfaceWalkScope = '';
    this.interfaceGeneration = -1;
    this.interfaceWalkSummary = '';
    this.interfaceRows = [];
  }

  private mergeInterfaceWalk(limited: boolean = false): void {
    const root: string = this.activeWalkRoot;
    const rows: InterfaceDatum[] = this.snmpRows.filter((row: SnmpRow) => row.oid.startsWith(root + '.')).map((row: SnmpRow): InterfaceDatum => {
      return { oid: row.oid, value: this.snmpValueText(row), type: row.type, truncated: row.truncated };
    });
    this.interfaceWalkHistory.set(root, rows);
    this.interfaceWalkTimes.set(root, new Date().toISOString() + (limited ? ' · 达到上限，结果不完整' : ''));
    const combined: InterfaceDatum[] = [];
    this.interfaceWalkHistory.forEach((column: InterfaceDatum[]) => column.forEach((row: InterfaceDatum) => combined.push(row)));
    this.interfaceRows = interfaceStatuses(combined);
    if (this.vlanBridgeBatch) this.vlanBridgeRows = vlanBridgeInventory(combined);
    else if (root.startsWith('1.3.6.1.2.1.17.')) this.bridgeRows = bridgeInventory(combined);
    this.interfaceWalkSummary = '已汇总 ' + this.interfaceWalkHistory.size + ' 个指标，各指标可能来自不同查询时间';
  }

  private snmpValueText(row: SnmpRow): string {
    let value: string = row.value;
    if (row.hex && row.type === 4) {
      try {
        const bytes = new Uint8Array(row.value.length / 2);
        for (let i: number = 0; i < bytes.length; i++) bytes[i] = parseInt(row.value.substring(i * 2, i * 2 + 2), 16);
        const text: string = util.TextDecoder.create('utf-8', { fatal: true }).decodeWithStream(bytes);
        value = /[\x00-\x08\x0e-\x1f]/.test(text) ? '十六进制：' + row.value : text;
      } catch (err) { value = '十六进制：' + row.value; }
    } else if (row.hex) value = '十六进制：' + row.value;
    return value + (row.truncated ? ' [值已截断]' : '');
  }

  private endSnmpPolling(): void {
    this.activeSnooping = undefined;
    if (this.snmpTimer !== -1) clearInterval(this.snmpTimer);
    this.snmpTimer = -1; this.snmpStopPending = false; this.snmpActive = false; this.activeWalkRoot = ''; this.snmpCommunity = ''; this.snmpPendingRow = undefined;
  }

  private async stopSnmp(): Promise<void> {
    if (!this.snmpActive || !this.client) return;
    this.endInterfaceBatch();
    this.snmpStopPending = true;
    if (this.reading) {
      this.snmpMessage = '等待当前蓝牙读取结束后停止';
      return;
    }
    const client = this.client;
    this.reading = true; this.snmpIo = true;
    this.snmpStopPending = false;
    try {
      await this.scanCommand([5], '0d000000-7645-5350-3332-2d50524f4253');
      if (this.client === client) this.snmpMessage = '正在停止 SNMP 查询';
    } catch (err) {
      if (this.client === client) this.snmpMessage = '取消未确认：' + String(err);
    } finally { if (this.client === client) { this.reading = false; this.snmpIo = false; } }
  }

  private async beginSsdp(): Promise<void> {
    if (this.reading || this.foregroundBusy()) return;
    const source: ResultSource = this.captureSource('SSDP', '当前以太网组播域');
    this.stopRefresh(); this.reading = true;
    try {
      await this.scanCommand([1], '0e000000-7645-5350-3332-2d50524f4253');
      this.recordSource(source);
      this.ssdpActive = true; this.ssdpRows = []; this.ssdpCursor = this.ssdpPart = 0; this.ssdpTask = -1;
      this.ssdpCurrent = { ip: '', server: '', location: '', usn: '', service: '', truncated: false };
      this.ssdpMessage = '正在发现 UPnP 服务'; this.ssdpTimer = setInterval(() => this.pollSsdp(), 500);
    } catch (err) { this.ssdpMessage = '发现启动失败：' + String(err); this.startRefresh(); }
    finally { this.reading = false; }
  }

  private async pollSsdp(): Promise<void> {
    if (this.reading || !this.client || !this.ssdpActive) return;
    if (this.ssdpStopPending) { await this.stopSsdp(); return; }
    const client = this.client;
    this.reading = true;
    try {
      const c = await this.scanCommand([3, this.ssdpCursor, this.ssdpPart], '0e000000-7645-5350-3332-2d50524f4253');
      const response = await client.readCharacteristicValue(c);
      if (this.client !== client || !this.ssdpActive) return;
      const data = JSON.parse(util.TextDecoder.create('utf-8').decodeWithStream(new Uint8Array(response.characteristicValue))) as SsdpPage;
      if (this.ssdpTask !== -1 && this.ssdpTask !== data.task) throw new Error('发现任务已变化');
      this.ssdpTask = data.task;
      if (data.ip) {
        this.ssdpCurrent.ip = data.ip; this.ssdpCurrent.truncated = data.truncated || false;
        if (data.field === 0) this.ssdpCurrent.server = data.value || '';
        else if (data.field === 1) this.ssdpCurrent.location = data.value || '';
        else if (data.field === 2) this.ssdpCurrent.usn = data.value || '';
        else if (data.field === 3) this.ssdpCurrent.service = data.value || '';
        if (data.next > this.ssdpCursor) {
          const row: SsdpRow = { ip: this.ssdpCurrent.ip, server: this.ssdpCurrent.server, location: this.ssdpCurrent.location, usn: this.ssdpCurrent.usn, service: this.ssdpCurrent.service, truncated: this.ssdpCurrent.truncated };
          this.ssdpRows = this.ssdpRows.concat([row]); this.ssdpCurrent = { ip: '', server: '', location: '', usn: '', service: '', truncated: false };
        }
      }
      this.ssdpCursor = data.next; this.ssdpPart = data.part;
      this.ssdpMessage = (data.state === 1 ? '发现中' : data.state === 2 ? '发现结束' : data.state === 3 ? '已取消' : '发现失败 ' + data.error) + ' · ' + data.count + ' 条服务响应 · ' + (data.ms / 1000).toFixed(1) + ' 秒' + (data.limited ? ' · 超出 32 条上限，结果不完整' : '');
      if (data.state !== 1 && this.ssdpCursor >= data.count) { this.endSsdpPolling(); this.startRefresh(); }
    } catch (err) { if (this.client !== client || !this.ssdpActive) return; this.ssdpMessage = '结果读取失败：' + String(err); this.endSsdpPolling(); this.startRefresh(); }
    finally {
      this.reading = false;
      if (this.ssdpStopPending && this.ssdpActive && this.client === client) await this.stopSsdp();
    }
  }

  private endSsdpPolling(): void {
    if (this.ssdpTimer !== -1) clearInterval(this.ssdpTimer);
    this.ssdpTimer = -1; this.ssdpActive = false; this.ssdpStopPending = false;
  }

  private async stopSsdp(): Promise<void> {
    const client = this.client;
    if (!client || !this.ssdpActive) return;
    if (this.reading) {
      this.ssdpStopPending = true;
      this.ssdpMessage = '等待当前蓝牙读取结束后停止';
      return;
    }
    this.ssdpStopPending = false;
    this.reading = true;
    try { await this.scanCommand([2], '0e000000-7645-5350-3332-2d50524f4253'); if (this.client === client) this.ssdpMessage = '正在停止发现'; }
    catch (err) { if (this.client === client) this.ssdpMessage = '停止失败：' + String(err); }
    finally { this.reading = false; }
  }

  private async beginMdns(): Promise<void> {
    if (this.reading || this.foregroundBusy()) return;
    const source: ResultSource = this.captureSource('mDNS', this.mdnsFilter.trim() || '自动枚举');
    this.stopRefresh(); this.reading = true;
    try {
      const filter: string = this.mdnsFilter.trim();
      if (filter && (!/^_[a-zA-Z0-9-]+\._(tcp|udp)$/.test(filter) || filter.length > 69)) throw new Error('服务类型例如 _http._tcp，留空自动枚举');
      const uuid: string = '0f000000-7645-5350-3332-2d50524f4253';
      await this.scanCommand([1], uuid);
      const bytes: number[] = [];for (let i: number = 0; i < filter.length; i++) bytes.push(filter.charCodeAt(i));
      for (let i: number = 0; i < bytes.length; i += 19) await this.scanCommand([2, ...bytes.slice(i, i + 19)], uuid);
      await this.scanCommand([3], uuid);
      this.recordSource(source);
      this.mdnsRows = []; this.mdnsCursor = this.mdnsPart = 0; this.mdnsTask = -1; this.mdnsActive = true;
      this.mdnsCurrent = { instance: '', hostname: '', service: '', addresses: '', txt: '', port: 0, truncated: false };
      this.mdnsMessage = '正在发现 mDNS 服务'; this.mdnsTimer = setInterval(() => this.pollMdns(), 500);
    } catch (err) { this.mdnsMessage = '发现启动失败：' + String(err); this.startRefresh(); }
    finally { this.reading = false; }
  }

  private async pollMdns(): Promise<void> {
    if (this.reading || !this.client || !this.mdnsActive) return;
    if (this.mdnsStopPending) { await this.stopMdns(); return; }
    const client = this.client;
    this.reading = true;
    try {
      const c = await this.scanCommand([5, this.mdnsCursor, this.mdnsPart], '0f000000-7645-5350-3332-2d50524f4253');
      const response = await client.readCharacteristicValue(c);
      if (this.client !== client || !this.mdnsActive) return;
      const data = JSON.parse(util.TextDecoder.create('utf-8').decodeWithStream(new Uint8Array(response.characteristicValue))) as MdnsPage;
      if (this.mdnsTask !== -1 && this.mdnsTask !== data.task) throw new Error('发现任务已变化');
      this.mdnsTask = data.task;
      if (data.field !== undefined) {
        this.mdnsCurrent.port = data.port || 0; this.mdnsCurrent.truncated = data.truncated || false;
        if (data.field === 0) this.mdnsCurrent.instance = data.value || '';
        else if (data.field === 1) this.mdnsCurrent.hostname = data.value || '';
        else if (data.field === 2) this.mdnsCurrent.service = data.value || '';
        else if (data.field === 3) this.mdnsCurrent.addresses = data.value || '';
        else if (data.field === 4) this.mdnsCurrent.txt = data.value || '';
        if (data.next > this.mdnsCursor) {
          const row: MdnsRow = { instance: this.mdnsCurrent.instance, hostname: this.mdnsCurrent.hostname, service: this.mdnsCurrent.service, addresses: this.mdnsCurrent.addresses, txt: this.mdnsCurrent.txt, port: this.mdnsCurrent.port, truncated: this.mdnsCurrent.truncated };
          this.mdnsRows = this.mdnsRows.concat([row]);this.mdnsCurrent = { instance: '', hostname: '', service: '', addresses: '', txt: '', port: 0, truncated: false };
        }
      }
      this.mdnsCursor = data.next; this.mdnsPart = data.part;
      this.mdnsMessage = (data.state === 1 ? '发现中' : data.state === 2 ? '发现结束' : data.state === 3 ? '已取消' : '发现失败 ' + data.error) + ' · ' + data.count + ' 条实例 · ' + (data.ms / 1000).toFixed(1) + ' 秒' + (data.limited ? ' · 已达上限，结果不完整' : '');
      if (data.state !== 1 && this.mdnsCursor >= data.count) { this.endMdnsPolling(); this.startRefresh(); }
    } catch (err) { if (this.client !== client || !this.mdnsActive) return; this.mdnsMessage = '结果读取失败：' + String(err); this.endMdnsPolling(); this.startRefresh(); }
    finally {
      this.reading = false;
      if (this.mdnsStopPending && this.mdnsActive && this.client === client) await this.stopMdns();
    }
  }

  private endMdnsPolling(): void {
    if (this.mdnsTimer !== -1) clearInterval(this.mdnsTimer);
    this.mdnsTimer = -1; this.mdnsActive = false; this.mdnsStopPending = false;
  }

  private async stopMdns(): Promise<void> {
    const client = this.client;
    if (!client || !this.mdnsActive) return;
    if (this.reading) {
      this.mdnsStopPending = true;
      this.mdnsMessage = '等待当前蓝牙读取结束后停止';
      return;
    }
    this.mdnsStopPending = false;
    this.reading = true;
    try { await this.scanCommand([4], '0f000000-7645-5350-3332-2d50524f4253'); if (this.client === client) this.mdnsMessage = '正在停止 mDNS 发现'; }
    catch (err) { if (this.client === client) this.mdnsMessage = '停止失败：' + String(err); }
    finally { this.reading = false; }
  }

  private useMdns(row: MdnsRow): void {
    if (this.foregroundBusy()) return;
    const address = row.addresses.split(/[,\s]+/).find(v => /^\d+\.\d+\.\d+\.\d+$/.test(v));
    if (!address) { this.mdnsMessage = '此记录没有可用于当前 IPv4 工具的地址'; return; }
    this.portTarget = address; this.portInput = row.port.toString();this.pingTarget = address;this.httpTarget = address;this.httpPort = row.port.toString();this.deviceIp = address;this.devicePort = row.port.toString();this.deviceName = row.instance;
    this.mdnsMessage = '已填入探测工具与设备档案'; this.selectedPage = 3; this.selectedTool = 1; this.showToolMenu = false;
  }

  private foregroundBusy(): boolean {
    return this.managementActive || this.scanActive || this.portActive || this.pingActive || this.terminalActive || this.httpActive || this.networkToolActive || this.configActive || this.snmpActive || this.ssdpActive || this.mdnsActive || this.batchActive || this.lldpListening || this.dhcpActive || this.traceActive || this.mtuActive;
  }

  private async beginBatch(): Promise<void> {
    if (this.reading || this.foregroundBusy()) return;
    const source: ResultSource = this.captureSource('批量 Ping', this.batchStart + ' - ' + this.batchEnd);
    this.stopRefresh(); this.reading = true;
    try {
      validateScanRange(this.batchStart, this.batchEnd, this.ip, this.subnetMask);
      await this.scanCommand([1, ...this.ipBytes(this.batchStart), ...this.ipBytes(this.batchEnd)], '10000000-7645-5350-3332-2d50524f4253');
      this.recordSource(source);
      this.batchRows = []; this.batchCursor = 0; this.batchTask = -1; this.batchActive = true;
      this.batchMessage = '正在批量 Ping'; this.batchTimer = setInterval(() => this.pollBatch(), 500);
    } catch (err) { this.batchMessage = '启动失败：' + String(err); this.startRefresh(); }
    finally { this.reading = false; }
  }

  private async pollBatch(): Promise<void> {
    if (this.reading || !this.client || !this.batchActive) return;
    if (this.batchStopPending) { await this.stopBatch(); return; }
    const client = this.client;
    this.reading = true;
    try {
      const c = await this.scanCommand([3, this.batchCursor & 255, this.batchCursor >> 8], '10000000-7645-5350-3332-2d50524f4253');
      const response = await client.readCharacteristicValue(c);
      if (this.client !== client || !this.batchActive) return;
      const data = JSON.parse(util.TextDecoder.create('utf-8').decodeWithStream(new Uint8Array(response.characteristicValue))) as BatchPage;
      if (this.batchTask !== -1 && this.batchTask !== data.task) throw new Error('批量任务已变化');
      this.batchTask = data.task; this.batchRows = this.batchRows.concat(data.rows); this.batchCursor = data.next;
      this.batchMessage = (data.state === 1 ? '探测中' : data.state === 2 ? '探测结束' : data.state === 3 ? '已取消' : '探测失败 ' + data.error) + ' · ' + data.done + '/' + data.total + ' · 收到 ' + data.count + ' 个地址回应 · ' + (data.ms / 1000).toFixed(1) + ' 秒' + (data.limited ? ' · 已达到 60 秒上限，结果不完整' : '');
      if (data.state !== 1 && this.batchCursor >= data.count) { this.endBatchPolling(); this.startRefresh(); }
    } catch (err) { if (this.client !== client || !this.batchActive) return; this.batchMessage = '结果读取失败：' + String(err); this.endBatchPolling(); this.startRefresh(); }
    finally {
      this.reading = false;
      if (this.batchStopPending && this.batchActive && this.client === client) await this.stopBatch();
    }
  }

  private endBatchPolling(): void {
    if (this.batchTimer !== -1) clearInterval(this.batchTimer);
    this.batchTimer = -1; this.batchActive = false; this.batchStopPending = false;
  }

  private async stopBatch(): Promise<void> {
    const client = this.client;
    if (!client || !this.batchActive) return;
    if (this.reading) {
      this.batchStopPending = true;
      this.batchMessage = '等待当前蓝牙读取结束后停止';
      return;
    }
    this.batchStopPending = false;
    this.reading = true;
    try { await this.scanCommand([2], '10000000-7645-5350-3332-2d50524f4253'); if (this.client === client) this.batchMessage = '正在停止批量 Ping'; }
    catch (err) { if (this.client === client) this.batchMessage = '停止失败：' + String(err); }
    finally { this.reading = false; }
  }

  private async scan(preferred: string = ''): Promise<void> {
    this.endInterfaceBatch();
    this.clearInterfaceWalk();
    if (this.managementActive) this.managementMessage = '重新连接，任务最终状态未确认';
    this.endManagement();
    this.endMtu();
    this.endTrace();
    this.endDhcp();
    this.reconnectAllowed = false; this.cancelReconnect(); this.reconnectAttempts = 0;
    this.endArpPolling();
    this.endPortPolling();
    this.endPingPolling();
    this.endTerminalPolling();
    this.endHttpPolling();
    this.endNetworkToolPolling();
    this.endConfigPolling();
    this.endSnmpPolling();
    this.endSsdpPolling();
    this.endMdnsPolling();
    this.endBatchPolling();
    this.stopRefresh();
    this.bluetoothConnected = false;
    this.resetHotspotStatus();
    this.snmpRows = [];
    this.bridgePort = '';
    this.interfaceIndex = '';
    this.notice = '正在连接，原有数据暂不可用';
    this.stopScan();
    const generation = this.scanGeneration;
    this.closeCurrentClient();
    try {
      const manager = abilityAccessCtrl.createAtManager();
      const permission = await new Promise<number>((resolve, reject) => {
        manager.requestPermissionsFromUser(this.getUIContext().getHostContext(),
          ['ohos.permission.ACCESS_BLUETOOTH'], (error, result) => {
            if (error) reject(error);
            else resolve(result.authResults[0]);
          });
      });
      if (this.scanGeneration !== generation) return;
      if (permission !== abilityAccessCtrl.GrantStatus.PERMISSION_GRANTED) {
        this.phase = '蓝牙权限未授权，请在系统设置中允许后重试';
        this.notice = this.phase;
        return;
      }
      this.phase = '正在扫描 ESP32-Probe';
      this.scanning = true;
      this.preferredProbeId = preferred;
      this.reconnectAllowed = true;
      ble.on('BLEDeviceFind', this.onFound);
      ble.startBLEScan([{}], { interval: 0, dutyMode: ble.ScanDuty.SCAN_MODE_LOW_LATENCY });
      if (this.scanGeneration !== generation) return;
      this.scanTimeout = setTimeout(() => {
        if (this.scanGeneration !== generation) return;
        this.stopScan();
        this.reconnectAllowed = false;
        this.phase = preferred ? '附近未找到上次连接的探针，可重新查找' : '附近未找到探针，可重新查找';
      }, 10000);
    } catch (err) {
      if (this.scanGeneration !== generation) return;
      this.stopScan();
      this.reconnectAllowed = false;
      this.phase = '扫描失败：' + String(err);
    }
  }

  private endManagement(): void {
    this.managementGeneration++;
    if (this.managementReading) this.reading = false;
    this.managementReading = false;
    if (this.managementTimer !== -1) clearInterval(this.managementTimer);
    this.managementTimer = -1; this.managementActive = false; this.managementStopRequested = false; this.healthJob = 0; this.managementDeviceId = 0;
  }

  private async beginManagement(deviceId: number = 0): Promise<void> {
    if (this.reading || this.foregroundBusy() || !this.client) return;
    if ((this.hotspotOn || this.hotspotBusy) && !this.queuedHealthSupported) {
      this.managementMessage = '请关闭热点并等待切换完成后再检测';
      return;
    }
    const activeClient = this.client;
    const generation: number = ++this.managementGeneration;
    const current = (): boolean => this.client === activeClient && generation === this.managementGeneration;
    let uncertain: boolean = false;
    this.reading = true; this.managementReading = true; this.stopRefresh();
    try {
      const request = managementStart(this.managementIp, this.managementFull && !this.managementIp.trim() ? '' : this.managementPorts, this.managementFull);
      uncertain = true;
      const queued = this.queuedHealthSupported === true;
      const response = await this.unifiedTransport.request(activeClient, current,
        queued ? 0x17 : 0x16, queued ? JSON.stringify({
          op: 'submit_health', ip: request.ip, ports: request.ports, full: request.full === true
        }) : JSON.stringify(request));
      if (!current()) throw new Error('连接已变化，启动结果未确认');
      if (response.status !== 0) {
        uncertain = false;
        if (response.status === 3 && response.payload === '{"error":"address_mode_unknown"}') {
          throw new Error('探针地址模式未确认，请先在总览核对网络配置');
        }
        throw new Error(managementFailure(response.status));
      }
      this.managementSubmittedIp = request.ip; this.managementSubmittedPorts = request.ports;
      this.managementTotal = request.ports.length + (request.full ? 6 : 1);
      this.managementBase = request.full ? 5 : 0;
      if (queued) {
        const job = JSON.parse(response.payload) as QueuedHealth;
        if (!Number.isInteger(job.job) || job.job <= 0 || job.state !== 1) throw new Error('任务编号无效');
        this.healthJob = job.job;
        this.managementTask = -1;
        this.managementOrigin = '';
      } else {
        this.setManagementOrigin(managementPage(response.payload, -1, 0));
      }
      this.managementDeviceId = deviceId;
      this.managementRows = []; this.managementFinalRefreshes = 0; this.managementStopRequested = false; this.managementActive = true;
      this.managementMessage = this.healthJob ? '已提交，等待检测' : '正在检测 · 0/' + this.managementTotal;
      this.managementTimer = setInterval(() => this.pollManagement(), 700);
    } catch (err) { if (generation !== this.managementGeneration) return; this.managementMessage = (uncertain ? '启动未确认：' : '请求未执行：') + String(err) + (uncertain ? '；请断开蓝牙取消可能已提交的任务' : ''); this.startRefresh(); }
    finally { if (generation === this.managementGeneration) { this.reading = false; this.managementReading = false; } }
  }

  private setManagementOrigin(page: ManagementPage): void {
    if (page.target !== this.managementSubmittedIp || page.total !== this.managementTotal ||
      (page.base || 0) !== this.managementBase) throw new Error('检测目标与提交参数不符');
    this.managementTask = page.task;
    this.managementDns = page.dns_server || ''; this.managementStatic = page.static || false;
    this.managementNetwork = page.local + '/' + page.mask + '/' + page.gw;
    const full = this.managementBase > 0;
    this.managementOrigin = (full ? '同轮体检 · ' : '管理目标 · ') + new Date().toISOString() +
      ' · ' + this.managementNetwork +
      (full ? ' · DNS ' + this.managementDns + (this.managementStatic ? ' · 静态地址' : ' · 自动地址') : '') +
      ' · ' + page.target + ' · TCP ' + (this.managementSubmittedPorts.join(',') || '无');
  }

  private async finishQueuedHealth(client: ble.GattClientDevice, job: number): Promise<void> {
    const generation = this.managementGeneration;
    const current = (): boolean => this.client === client &&
      this.healthJob === job && this.managementGeneration === generation;
    if (!current()) return;
    try {
      const reply = await this.unifiedTransport.request(client, current, 0x17,
        JSON.stringify({ op: 'ack', job: job }));
      if (current() && reply.status !== 0) this.managementMessage += ' · 结果释放未确认';
    } catch (err) {
      if (current()) this.managementMessage += ' · 结果释放未确认';
    }
    if (current()) { this.endManagement(); this.startRefresh(); }
  }

  private async pollManagement(): Promise<void> {
    if (this.reading || !this.client || !this.managementActive) return;
    if (this.managementStopRequested) { await this.stopManagement(); return; }
    const activeClient = this.client; let task: number = this.managementTask; const jobId = this.healthJob;
    const generation: number = this.managementGeneration;
    const current = (): boolean => this.client === activeClient && generation === this.managementGeneration &&
      this.healthJob === jobId && this.managementTask === task && this.managementActive;
    this.reading = true; this.managementReading = true;
    try {
      const rows: ManagementPage[] = []; let last: ManagementPage | undefined = undefined;
      let queueState = 0;
      for (let index: number = 0; index < this.managementTotal; index++) {
        const response = await this.unifiedTransport.request(activeClient, current,
          jobId ? 0x17 : 0x16, jobId ? JSON.stringify({ op: 'read', job: jobId, index: index }) :
            JSON.stringify({ op: 'read', task: task, index: index }));
        if (!current()) throw new Error('连接或任务已变化');
        if (response.status !== 0) throw new Error(managementFailure(response.status));
        let payload = response.payload;
        if (jobId) {
          const job = JSON.parse(payload) as QueuedHealth;
          if (job.job !== jobId || !Number.isInteger(job.state) || job.state < 1 || job.state > 7) throw new Error('任务已变化');
          if (job.state === 1) {
            this.managementMessage = '等待执行 · 队列第 ' + (job.position ?? 1) + ' 位' +
              (job.wait === 'hotspot' ? ' · 等待热点关闭' : '');
            return;
          }
          queueState = job.state;
          if (!job.result) {
            if (queueState < 4) return;
            if (index) throw new Error('第 ' + (index + 1) + ' 项结果缺失');
            this.managementMessage = queueState === 5 ? '已取消' : job.reason === 102 ?
              '检测未开始，探针地址模式未确认，请先核对网络配置' : '检测结果未读取 · 错误 ' + job.reason;
            await this.finishQueuedHealth(activeClient, jobId);
            return;
          }
          payload = JSON.stringify(job.result);
        }
        const page = managementPage(payload, task, index);
        if (task === -1) {
          this.setManagementOrigin(page);
          task = page.task;
        }
        if (page.total !== this.managementTotal || page.target !== this.managementSubmittedIp ||
          page.local + '/' + page.mask + '/' + page.gw !== this.managementNetwork || (page.base || 0) !== this.managementBase ||
          (this.managementBase > 0 && (page.dns_server !== this.managementDns || page.static !== this.managementStatic)) ||
          (index > this.managementBase && page.port !== this.managementSubmittedPorts[index - this.managementBase - 1])) throw new Error('结果来源或端口与任务不符');
        rows.push(page); last = page;
        if (this.managementStopRequested) break;
      }
      if (rows.length === this.managementTotal && last) {
        if (last.state === 2 && rows.some((row: ManagementPage) => row.status === 0)) {
          if (++this.managementFinalRefreshes > 2) throw new Error('最终结果未完整返回');
          this.managementMessage = '检测结束，正在读取完整结果'; return;
        }
        this.managementRows = rows;
        this.managementMessage = (queueState === 5 ? '已取消' : queueState >= 6 ? '检测中止' : last.state === 1 ? '检测中' : last.state === 2 ? '检测结束' : last.state === 3 ? '已取消' : '检测中止') +
          ' · ' + last.done + '/' + last.total + (rows.some((row: ManagementPage) => row.status === 6) ? ' · 跳过 ' + rows.filter((row: ManagementPage) => row.status === 6).length + ' 项' : '') + ' · ' + (last.ms / 1000).toFixed(1) + ' 秒' + (last.error ? ' · 错误 ' + last.error : '');
        const savedCheck = (jobId ? queueState === 4 : last.state === 2) ? this.deviceCheckResult(rows) : undefined;
        if (jobId && queueState >= 4) await this.finishQueuedHealth(activeClient, jobId);
        else if (!jobId && last.state !== 1) { this.endManagement(); this.startRefresh(); }
        if (savedCheck) await this.persistDeviceCheck(savedCheck);
      }
    } catch (err) { if (generation !== this.managementGeneration) return; this.managementMessage = '读取中断，最终状态未确认：' + String(err); this.endManagement(); this.startRefresh(); }
    finally { if (generation === this.managementGeneration) { this.reading = false; this.managementReading = false; } }
  }

  private deviceCheckResult(rows: ManagementPage[]): DeviceCheck | undefined {
    if (!(this.managementDeviceId > 0) || this.managementBase !== 0 ||
      this.managementSubmittedPorts.length !== 1 || rows.length !== 2) return undefined;
    const port = this.managementSubmittedPorts[0];
    if (rows.some((row: ManagementPage): boolean => row.status === 0) ||
      rows[0].kind !== 1 || rows[1].kind !== 2 || rows[1].port !== port) return undefined;
    return {
      deviceId: this.managementDeviceId, ip: this.managementSubmittedIp, port: port,
      finished: Date.now(), network: this.managementNetwork,
      summary: rows.map((row: ManagementPage): string => managementLabel(row)).join(' · ')
    };
  }

  private async loadDevices(favorites: boolean = this.requestedFavorites ?? this.favoritesOnly,
    limit: number = this.requestedDeviceLimit ?? this.deviceLimit): Promise<void> {
    const request = ++this.deviceRequest;
    this.devicesLoading = true;
    this.requestedFavorites = favorites;
    this.requestedDeviceLimit = limit;
    try {
      const rows = await this.localStore.devices(favorites, limit + 1);
      if (request !== this.deviceRequest) return;
      this.favoritesOnly = favorites;
      this.deviceLimit = limit;
      this.deviceRows = rows;
    } catch (err) {
      if (request === this.deviceRequest) this.storageMessage = '读取设备档案失败：' + String(err);
    } finally {
      if (request === this.deviceRequest) {
        this.devicesLoading = false;
        this.requestedFavorites = undefined;
        this.requestedDeviceLimit = undefined;
      }
    }
  }

  private async persistDeviceCheck(check: DeviceCheck): Promise<void> {
    try {
      await this.localStore.saveDeviceCheck(check);
      await this.loadDevices();
    } catch (err) {
      this.storageMessage = '复查结果保存失败：' + String(err);
    }
  }

  private async stopManagement(): Promise<void> {
    if (!this.managementActive) return;
    this.managementStopRequested = true; this.managementMessage = '正在停止，等待当前读写和板端资源清理';
    if (this.reading || !this.client) return;
    const generation: number = this.managementGeneration;
    this.reading = true; this.managementReading = true; const activeClient = this.client; const task: number = this.managementTask;
    const job = this.healthJob;
    const current = (): boolean => this.client === activeClient && this.managementGeneration === generation &&
      this.managementTask === task && this.healthJob === job && this.managementActive;
    try {
      const response = await this.unifiedTransport.request(activeClient, current,
        job ? 0x17 : 0x16, job ? JSON.stringify({ op: 'cancel', job: job }) : JSON.stringify({ op: 'stop', task: task }));
      if (!current()) return;
      if (response.status !== 0) throw new Error(managementFailure(response.status));
      if (!job) managementPage(response.payload, task, 0);
      this.managementStopRequested = false;
    } catch (err) { if (generation !== this.managementGeneration) return; this.managementMessage = '停止未确认：' + String(err) + '；请断开蓝牙取消'; this.endManagement(); this.startRefresh(); }
    finally { if (generation === this.managementGeneration) { this.reading = false; this.managementReading = false; } }
  }

  private fillRtspPreset(hikvision: boolean, substream: boolean): void {
    try {
      this.rtspInput = rtspPreset(this.rtspHost, hikvision, substream, hikvision ? this.rtspHikvisionChannel : this.rtspTpChannel);
      this.rtspMessage = '';
    } catch (err) { this.rtspMessage = String(err); }
  }

  private async copyRtsp(): Promise<void> {
    if (this.rtspOpening) return;
    let address: string;
    try { address = rtspAddress(this.rtspInput); }
    catch (err) { this.rtspMessage = String(err); return; }
    this.rtspOpening = true;
    try {
      const data = pasteboard.createData(pasteboard.MIMETYPE_TEXT_PLAIN, address);
      const property = data.getProperty();
      property.shareOption = pasteboard.ShareOption.LOCALDEVICE;
      data.setProperty(property);
      await pasteboard.getSystemPasteboard().setData(data);
      this.rtspMessage = '已复制到本机剪贴板，可在播放器中粘贴。';
    } catch (err) {
      this.rtspMessage = '复制失败，请长按地址输入框手动复制。';
    } finally { this.rtspOpening = false; }
  }

  private async openRtsp(): Promise<void> {
    if (this.rtspOpening) return;
    const input = this.rtspInput;
    let address: string;
    try { address = rtspAddress(input); }
    catch (err) { this.rtspMessage = String(err); return; }
    this.rtspOpening = true;
    try {
      const context = this.getUIContext().getHostContext() as common.UIAbilityContext;
      await context.startAbility({ action: 'ohos.want.action.viewData', uri: address, type: 'video/*' });
      this.rtspMessage = '已交给播放器处理，是否播放成功请在播放器中确认。可返回复制地址或重试。';
    } catch (err) {
      this.rtspMessage = '未能打开。可在支持 RTSP 的播放器中手动输入流地址，账号密码请在播放器中填写。';
    } finally { this.rtspOpening = false; }
  }

  private endMtu(): void { if (this.mtuTimer !== -1) clearInterval(this.mtuTimer); this.mtuTimer = -1; this.mtuActive = false; this.mtuJob = 0; this.mtuStopPending = false; }

  private async beginMtu(): Promise<void> {
    if (this.reading || this.foregroundBusy()) return;
    const client = this.client;
    const access = this.accessGeneration;
    const origin: string = new Date().toISOString() + ' · ' + this.networkIdentity + ' · ' + this.mtuTarget;
    this.reading = true; this.stopRefresh();
    try {
      if (!client) throw new Error('请先连接探针');
      const address = this.ipBytes(this.mtuTarget);
      if (this.queuedMtuSupported) {
        const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x17,
          JSON.stringify({ op: 'submit_mtu', ip: address.join('.') }));
        if (this.client !== client) return;
        if (reply.status !== 0) throw new Error(reply.status === 3 ? '队列已满' : '探针拒绝任务，状态 ' + reply.status);
        const job = JSON.parse(reply.payload) as QueuedMtu;
        if (!Number.isInteger(job.job) || job.job <= 0) throw new Error('任务编号无效');
        this.mtuJob = job.job;
      } else {
        await this.scanCommand([1, ...address], '14000000-7645-5350-3332-2d50524f4253');
      }
      if (this.client !== client) return;
      this.mtuOrigin = origin; this.mtuGeneration = access; this.mtuSummary = ''; this.mtuTask = -1; this.mtuActive = true; this.mtuMessage = this.mtuJob ? '已提交，等待测量' : '正在测量';
      this.mtuTimer = setInterval(() => this.pollMtu(), 1000);
    } catch (err) { if (this.client === client) { this.mtuMessage = '启动失败：' + String(err); this.startRefresh(); } }
    finally { if (this.client === client) this.reading = false; }
  }

  private async pollMtu(): Promise<void> {
    if (this.reading || !this.client) return;
    if (this.mtuStopPending) { await this.stopMtu(); return; }
    this.reading = true; const activeClient = this.client;
    try {
      const jobId = this.mtuJob;
      let queued: QueuedMtu | undefined;
      let page: MtuPage | undefined;
      if (jobId) {
        const reply = await this.unifiedTransport.request(activeClient, () => this.client === activeClient, 0x17,
          JSON.stringify({ op: 'read', job: jobId }));
        if (this.client !== activeClient || this.mtuJob !== jobId) return;
        if (reply.status !== 0) throw new Error('任务读取失败，状态 ' + reply.status);
        queued = JSON.parse(reply.payload) as QueuedMtu;
        if (queued.job !== jobId || !Number.isInteger(queued.state) || queued.state < 1 || queued.state > 7) {
          throw new Error('任务已变化');
        }
        if (queued.state === 1) {
          this.mtuMessage = '等待执行 · 队列第 ' + (queued.position ?? 1) + ' 位' +
            (queued.wait === 'hotspot' ? ' · 等待热点关闭' : '');
          return;
        }
        page = queued.result;
      } else {
        const characteristic = await this.scanCommand([0], '14000000-7645-5350-3332-2d50524f4253');
        if (this.client !== activeClient) return;
        const response = await activeClient.readCharacteristicValue(characteristic);
        if (this.client !== activeClient) return;
        page = JSON.parse(util.TextDecoder.create('utf-8').decodeWithStream(new Uint8Array(response.characteristicValue))) as MtuPage;
      }
      let resultIssue = '';
      if (page?.capped && (page.passed !== 1500 || page.failed || page.inconclusive || page.inconsistent)) {
        resultIssue = '探测上限与测量结果不一致';
      } else if (page && this.mtuTask !== -1 && this.mtuTask !== page.task) {
        resultIssue = '任务已变化';
      }
      if (resultIssue) {
        if (!queued || queued.state < 4) throw new Error(resultIssue);
        this.mtuSummary = '';
      } else if (page) {
        this.mtuTask = page.task;
        this.mtuMessage = (page.state === 1 ? '测量中' : page.state === 2 ? '测量结束' : page.state === 3 ? '已取消' : '测量失败') + ' · ' + page.probes + ' 包' + (page.error ? ' · 错误 ' + page.error : '');
        this.mtuSummary = '已确认可通过：' + (page.passed ? page.passed + ' 字节' : '尚未证实') + '\n最小明确分片响应大小：' + (page.failed ? page.failed + ' 字节' : '未收到') + '\n最近探测：' + page.last_size + ' 字节 · ' + (page.last_kind === 0 ? '未响应' : page.last_kind === 1 ? '完整回应' : page.last_kind === 2 ? '需要分片' : page.last_kind === 3 ? '其他不可达' : 'TTL超时') + (page.advertised_mtu ? '\n对端报告 MTU：' + page.advertised_mtu + '（声明值）' : '') + (page.capped ? '\n达到1500字节测试上限，只证明至少可通过1500。' : '') + (page.inconclusive ? '\n结论不充分，超时未用于缩小上限。' : '') + (page.inconsistent ? '\n响应证据不一致，不能形成可靠结论。' : '');
      }
      if (queued && queued.state === 3) this.mtuMessage = '正在取消';
      if (queued && queued.state >= 4) {
        if (queued.state !== 4) this.mtuMessage = queued.state === 5 ? '已取消' : '任务未完成 · 错误 ' + queued.reason;
        else if (resultIssue) this.mtuMessage = '任务已结束，结果无效：' + resultIssue;
        else if (!page) this.mtuMessage = '任务已结束，结果未读取';
        try {
          const ack = await this.unifiedTransport.request(activeClient, () => this.client === activeClient, 0x17,
            JSON.stringify({ op: 'ack', job: jobId }));
          if (this.client === activeClient && ack.status !== 0) this.mtuMessage += ' · 结果释放未确认';
        } catch (ackError) {
          if (this.client === activeClient) this.mtuMessage += ' · 结果释放未确认';
        }
        if (this.client === activeClient) { this.endMtu(); this.startRefresh(); }
      } else if (!queued && page && page.state !== 1) { this.endMtu(); this.startRefresh(); }
    } catch (err) {
      if (this.client === activeClient) { this.mtuMessage = '读取未完成：' + String(err); this.endMtu(); this.startRefresh(); }
    } finally {
      if (this.client === activeClient) this.reading = false;
      if (this.mtuStopPending && this.mtuActive && this.client === activeClient) await this.stopMtu();
    }
  }

  private async stopMtu(): Promise<void> {
    if (!this.mtuActive || !this.client) return;
    if (this.reading) {
      this.mtuStopPending = true;
      this.mtuMessage = '等待当前蓝牙读取结束后停止';
      return;
    }
    this.mtuStopPending = false;
    this.reading = true;
    const client = this.client;
    try {
      if (this.mtuJob && client) {
        const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x17,
          JSON.stringify({ op: 'cancel', job: this.mtuJob }));
        if (reply.status !== 0) throw new Error('取消失败，状态 ' + reply.status);
      } else {
        await this.scanCommand([2], '14000000-7645-5350-3332-2d50524f4253');
      }
      if (this.client === client) this.mtuMessage = '正在取消';
    }
    catch (err) { if (this.client === client) this.mtuMessage = '取消未确认：' + String(err); }
    finally { if (this.client === client) this.reading = false; }
  }

  private endTrace(): void {
    if (this.traceTimer !== -1) clearInterval(this.traceTimer);
    this.traceTimer = -1; this.traceActive = false; this.traceJob = 0; this.traceStopPending = false;
  }

  private async beginTrace(): Promise<void> {
    if (this.reading || this.foregroundBusy()) return;
    const client = this.client;
    const access = this.accessGeneration;
    const origin: string = new Date().toISOString() + ' · ' + this.networkIdentity + ' · 目标 ' + this.traceTarget;
    this.reading = true; this.stopRefresh();
    try {
      if (!/^([1-9]|1[0-6])$/.test(this.traceHops)) throw new Error('跳数须为1–16');
      const ip = this.ipBytes(this.traceTarget);
      if (this.queuedTraceSupported && client) {
        const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x17,
          JSON.stringify({ op: 'submit_trace', ip: ip.join('.'), count: Number(this.traceHops) }));
        if (client !== this.client) return;
        if (reply.status !== 0) throw new Error('任务提交失败，状态 ' + reply.status);
        const job = JSON.parse(reply.payload) as QueuedTrace;
        if (!Number.isInteger(job.job) || job.job <= 0 || job.state !== 1) throw new Error('任务编号无效');
        this.traceJob = job.job;
      } else {
        await this.scanCommand([1, ...ip, Number(this.traceHops)], '13000000-7645-5350-3332-2d50524f4253');
        if (client !== this.client) return;
      }
      this.traceOrigin = origin; this.traceGeneration = access;
      this.traceRows = []; this.traceTask = -1; this.traceActive = true; this.traceMessage = this.traceJob ? '已提交，等待探测' : '正在探测逐跳响应';
      this.traceTimer = setInterval(() => this.pollTrace(), 1000);
    } catch (err) { if (this.client === client) { this.traceMessage = '启动失败：' + String(err); this.startRefresh(); } }
    finally { if (this.client === client) this.reading = false; }
  }

  private async pollTrace(): Promise<void> {
    if (this.reading || !this.client) return;
    if (this.traceStopPending) { await this.stopTrace(); return; }
    this.reading = true; const activeClient = this.client;
    const jobId = this.traceJob;
    try {
      const rows: TracePage[] = [];
      let count = 1;
      let state = 1;
      let limited = false;
      let reason = 0;
      let queuedState = 0;
      let missingHop = 0;
      for (let index = 0; index < count; index++) {
        let page: TracePage | undefined;
        if (jobId) {
          const reply = await this.unifiedTransport.request(activeClient, () => this.client === activeClient, 0x17,
            JSON.stringify({ op: 'read', job: jobId, index: index }));
          if (this.client !== activeClient || this.traceJob !== jobId) return;
          if (reply.status !== 0) throw new Error('任务读取失败，状态 ' + reply.status);
          const job = JSON.parse(reply.payload) as QueuedTrace;
          if (job.job !== jobId || !Number.isInteger(job.state) || job.state < 1 || job.state > 7) {
            throw new Error('任务已变化');
          }
          if (job.state === 1) {
            this.traceMessage = '等待执行 · 队列第 ' + (job.position ?? 1) + ' 位' +
              (job.wait === 'hotspot' ? ' · 等待热点关闭' : '');
            return;
          }
          if (!index) { queuedState = job.state; reason = job.reason; }
          page = job.result;
          if (!page && index) {
            if (queuedState < 4 || job.state < 4) throw new Error('第 ' + (index + 1) + ' 跳结果缺失');
            missingHop = index + 1;
            break;
          }
          if (!page) break;
        } else {
          const characteristic = await this.scanCommand([3, index], '13000000-7645-5350-3332-2d50524f4253');
          if (this.client !== activeClient) return;
          const response = await activeClient.readCharacteristicValue(characteristic);
          if (this.client !== activeClient) return;
          page = JSON.parse(util.TextDecoder.create('utf-8').decodeWithStream(
            new Uint8Array(response.characteristicValue))) as TracePage;
        }
        if (!jobId && page.error) throw new Error('探测失败 ' + page.error);
        if (this.traceTask !== -1 && this.traceTask !== page.task) throw new Error('任务已变化');
        this.traceTask = page.task;
        if (!index) {
          count = Math.min(16, page.count);
          state = page.state;
          limited = page.limited;
          if (!reason) reason = page.error;
        }
        if (index < count && page.hop !== index + 1) throw new Error('跳号与请求不匹配');
        if (page.hop) rows.push(page);
        if (this.traceStopPending && index + 1 < count) return;
      }
      this.traceRows = rows;
      const label = queuedState === 3 ? '正在取消' : queuedState === 5 || state === 3 ? '已取消' :
        queuedState >= 6 || state === 4 ? '任务异常' : state === 2 ? '探测结束' : '探测中';
      this.traceMessage = (queuedState === 4 && state === 1 ? '任务已结束，结果未读取' : label) +
        ' · ' + rows.length + ' 跳' + (limited ? ' · 已达最大跳数' : '') + (reason ? ' · 错误 ' + reason : '');
      if (missingHop) {
        this.traceMessage = '结果不完整 · 第 ' + missingHop + ' 跳结果缺失 · 已读取 ' + rows.length + ' 跳';
      } else if (state === 2 && (!jobId || queuedState === 4)) {
        const targetReplied = rows.some((row: TracePage): boolean => row.kind === 1);
        this.traceMessage += targetReplied ? ' · 已收到目标响应' : ' · 未收到目标响应';
      }
      if (jobId && queuedState >= 4) {
        try {
          const ack = await this.unifiedTransport.request(activeClient, () => this.client === activeClient, 0x17,
            JSON.stringify({ op: 'ack', job: jobId }));
          if (this.client === activeClient && ack.status !== 0) this.traceMessage += ' · 结果释放未确认';
        } catch (ackError) {
          if (this.client === activeClient) this.traceMessage += ' · 结果释放未确认';
        }
      }
      if (this.client === activeClient && (queuedState >= 4 || (!jobId && state !== 1))) {
        this.endTrace(); this.startRefresh();
      }
    } catch (err) {
      if (this.client === activeClient) { this.traceMessage = '读取未完成：' + String(err); this.endTrace(); this.startRefresh(); }
    } finally {
      if (this.client === activeClient) this.reading = false;
      if (this.traceStopPending && this.traceActive && this.client === activeClient) await this.stopTrace();
    }
  }

  private async stopTrace(): Promise<void> {
    if (!this.traceActive || !this.client) return;
    if (this.reading) {
      this.traceStopPending = true;
      this.traceMessage = '等待当前蓝牙读取结束后停止';
      return;
    }
    this.traceStopPending = false;
    this.reading = true;
    const client = this.client;
    try {
      if (this.traceJob) {
        const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x17,
          JSON.stringify({ op: 'cancel', job: this.traceJob }));
        if (reply.status !== 0) throw new Error('状态 ' + reply.status);
      } else {
        await this.scanCommand([2], '13000000-7645-5350-3332-2d50524f4253');
      }
      if (this.client === client) this.traceMessage = '正在取消';
    } catch (err) {
      if (this.client === client) this.traceMessage = '取消未确认：' + String(err);
    } finally { if (this.client === client) this.reading = false; }
  }

  private endDhcp(): void {
    if (this.dhcpTimer !== -1) clearInterval(this.dhcpTimer);
    this.dhcpTimer = -1; this.dhcpActive = false; this.dhcpStopPending = false;
  }

  private async beginDhcp(): Promise<void> {
    if (this.reading || this.foregroundBusy()) return;
    const client = this.client;
    if (!client) return;
    const generation = this.accessGeneration;
    const origin: string = new Date().toISOString() + ' · ' + this.networkIdentity;
    this.dhcpIo = true; this.reading = true; this.stopRefresh();
    try {
      this.dhcpUnified = this.dhcpSupported;
      let task = -1;
      if (this.dhcpUnified) {
        const accepted = await this.requestOffer('{}', -1);
        task = accepted.task;
      } else {
        await this.scanCommand([1], '12000000-7645-5350-3332-2d50524f4253');
      }
      if (this.client !== client) return;
      this.dhcpGeneration = generation;
      this.dhcpOrigin = origin;
      this.dhcpSwitchNote = '';
      this.snoopingResult = '';
      this.dhcpRows = []; this.dhcpTask = task; this.dhcpActive = true; this.dhcpMessage = '正在收集 Offer，约5秒';
      this.dhcpTimer = setInterval(() => this.pollDhcp(), 1000);
    } catch (err) {
      if (this.client !== client) return;
      this.dhcpMessage = '启动失败：' + String(err) + (this.dhcpOrigin ? ' · 下方为上一次探测记录' : '');
      this.startRefresh();
    }
    finally { if (this.client === client) { this.dhcpIo = false; this.reading = false; } }
  }

  private async pollDhcp(): Promise<void> {
    if (this.reading || !this.client || !this.dhcpActive) return;
    if (this.dhcpStopPending) { await this.stopDhcp(); return; }
    this.dhcpIo = true; this.reading = true; const activeClient = this.client;
    try {
      let revision: number | undefined = undefined;
      const rows: DhcpPage[] = []; let count: number = 1; let state: number = 1; let limited: boolean = false;
      for (let index: number = 0; index < count; index++) {
        let page: DhcpPage;
        if (this.dhcpUnified) {
          page = await this.requestOffer(JSON.stringify({ op: 'read', task: this.dhcpTask, index: index }), this.dhcpTask);
        } else {
          const characteristic = await this.scanCommand([3, index], '12000000-7645-5350-3332-2d50524f4253');
          if (this.client !== activeClient || !this.dhcpActive) return;
          const response = await activeClient.readCharacteristicValue(characteristic);
          if (this.client !== activeClient || !this.dhcpActive) return;
          page = JSON.parse(util.TextDecoder.create('utf-8').decodeWithStream(new Uint8Array(response.characteristicValue))) as DhcpPage;
        }
        if (this.client !== activeClient || !this.dhcpActive) return;
        if (page.error) throw new Error('探测失败 ' + page.error);
        if (!Number.isInteger(page.task) || page.task <= 0 || !Number.isInteger(page.state) ||
          page.state < 1 || page.state > 4 || !Number.isInteger(page.count) ||
          page.count < 0 || page.count > 8 || typeof page.limited !== 'boolean') throw new Error('探测分页无效');
        if (this.dhcpTask !== -1 && this.dhcpTask !== page.task) throw new Error('任务已变化');
        this.dhcpTask = page.task;
        if ((page.index !== undefined && page.index !== index) ||
          (page.index === undefined) !== (page.revision === undefined) ||
          (page.revision !== undefined && (!Number.isInteger(page.revision) || page.revision < 0 || page.revision > 4294967295))) {
          throw new Error('Offer 页码或版本无效');
        }
        if (!index) {
          revision = page.revision;
          count = page.count; state = page.state; limited = page.limited;
        } else if (state !== 1 && (page.state !== state || page.count !== count || page.limited !== limited || page.revision !== revision)) {
          throw new Error('Offer 终态分页不一致');
        } else if (state === 1 && page.state !== 1) {
          this.dhcpMessage = '正在重新读取最终 Offer';
          return;
        } else if (state === 1 && (page.revision !== revision || page.count !== count || page.limited !== limited)) {
          this.dhcpMessage = 'Offer 已变化，正在重新读取';
          return;
        }
        if (this.dhcpStopPending && state === 1) return;
        limited = limited || page.limited;
        if (index < count) {
          if (page.source_mac !== undefined) {
            if (typeof page.source_mac !== 'string' || !/^([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}$/.test(page.source_mac)) {
              throw new Error('Offer 帧来源 MAC 无效');
            }
            page.source_mac = page.source_mac.toUpperCase();
          }
          if (!page.server || page.count < count ||
            rows.some((row: DhcpPage): boolean => row.server === page.server && row.source_mac === page.source_mac)) {
            throw new Error('Offer 分页不完整');
          }
          rows.push(page);
        }
      }
      if (state === 1 && count > 1 && revision === undefined) {
        this.dhcpMessage = '收集中 · 等待最终结果后显示多条 Offer';
        return;
      }
      this.dhcpRows = rows;
      this.dhcpMessage = (state === 1 ? '收集中' : state === 2 ? '收集结束' : state === 3 ? '已取消' : '任务异常') + ' · ' + rows.length + ' 条 Offer' + (limited ? ' · 达到容量，结果不完整' : '');
      if (state !== 1) { this.endDhcp(); this.startRefresh(); }
    } catch (err) { if (this.client !== activeClient || !this.dhcpActive) return; this.dhcpMessage = '读取未完成：' + String(err); this.endDhcp(); this.startRefresh(); }
    finally {
      if (this.client === activeClient) { this.dhcpIo = false; this.reading = false; }
      if (this.dhcpStopPending && this.dhcpActive && this.client === activeClient) await this.stopDhcp();
    }
  }

  private async stopDhcp(): Promise<void> {
    const client = this.client;
    if (!client || !this.dhcpActive) return;
    if (this.reading) {
      this.dhcpStopPending = true;
      this.dhcpMessage = '等待当前蓝牙读取结束后停止';
      return;
    }
    this.dhcpStopPending = false;
    this.dhcpIo = true; this.reading = true;
    try {
      if (this.dhcpUnified) {
        const page = await this.requestOffer(JSON.stringify({ op: 'cancel', task: this.dhcpTask }), this.dhcpTask);
        if (this.client === client) this.dhcpMessage = page.state === 1 ? '正在取消' : '正在读取最终 Offer';
      } else {
        await this.scanCommand([2], '12000000-7645-5350-3332-2d50524f4253');
        if (this.client === client) this.dhcpMessage = '正在取消';
      }
    }
    catch (err) { if (this.client === client) this.dhcpMessage = '取消未确认：' + String(err); }
    finally { if (this.client === client) { this.dhcpIo = false; this.reading = false; } }
  }


  private async requestOffer(body: string, expected: number): Promise<DhcpPage> {
    const client = this.client;
    if (!client) throw new Error('蓝牙未连接');
    const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x11, body);
    if (this.client !== client) throw new Error('蓝牙会话已变化');
    if (reply.status !== 0) throw new Error(reply.status === 3 ? '请检查网线、热点及其他运行中的任务' :
      reply.status === 1 ? '探测任务或分页已变化' : '探针返回状态 ' + reply.status);
    const page = JSON.parse(reply.payload) as DhcpPage;
    if (!Number.isInteger(page.task) || page.task < 1 || page.task > 4294967295 ||
      (expected !== -1 && page.task !== expected) || !Number.isInteger(page.state) ||
      page.state < 1 || page.state > 4) throw new Error('探测回执无效');
    return page;
  }

  private neighborsSupported: boolean = false;
  private lldpControlIo: boolean = false;
  private lldpStopPending: boolean = false;

  private async controlLldp(start: boolean): Promise<void> {
    const client = this.client;
    const access = this.accessGeneration;
    if (!client || (start && this.foregroundBusy())) return;
    if (this.reading) {
      if (!start && this.lldpBusy) {
        this.lldpStopPending = true;
        this.lldpMessage = '等待当前蓝牙读取结束后停止监听';
      }
      return;
    }
    this.reading = true; this.lldpControlIo = true;
    try {
      if (this.neighborsSupported) {
        await this.neighborRequest(JSON.stringify({ op: start ? 'start' : 'stop' }));
      } else await this.scanCommand([start ? 1 : 2], '11000000-7645-5350-3332-2d50524f4253');
      if (this.client !== client || this.accessGeneration !== access) return;
      if (start) {
        this.lldpListening = true;
        this.lldpRows = []; this.lldpNetwork = ''; this.lldpReadAt = '未读取';
      }
      this.lldpMessage = start ? '已请求监听30秒，请稍后读取；期间其他工具不可运行' : '已请求停止，等待板端恢复过滤';
    } catch (err) { if (this.client === client && this.accessGeneration === access) this.lldpMessage = '监听控制失败：' + String(err); }
    finally { if (this.client === client) { this.reading = false; this.lldpControlIo = false; } }
  }

  private async readLldp(): Promise<void> {
    if (this.reading || (this.foregroundBusy() && !this.lldpListening) || this.lldpBusy || !this.client) return;
    this.reading = true; this.lldpBusy = true; this.stopRefresh();
    const activeClient = this.client;
    const access = this.accessGeneration;
    try {
      const rows: LldpRow[] = []; let generation: number = -1; let count: number = 1; let evicted: number = 0; let listening: boolean = false;
      for (let index: number = 0; index < count; index++) {
        const row: LldpRow = { protocol: 'LLDP', management: '', managementV6: '', capabilities: 0, enabled: 0, source: '', fields: [], age: 0, remaining: 0, truncated: false };
        for (let field: number = 0; field < 5; field++) {
          let offset = 0;
          let value = '';
          do {
            let page: LldpPage;
            if (this.neighborsSupported) {
              page = await this.neighborRequest(JSON.stringify({ op: 'read', index: index, field: field, offset: offset }));
            } else {
              const characteristic = await this.scanCommand(offset ? [index, field, offset] : [index, field], '11000000-7645-5350-3332-2d50524f4253');
              if (this.client !== activeClient || this.lldpStopPending || this.accessGeneration !== access) return;
              const response = await activeClient.readCharacteristicValue(characteristic);
              if (this.client !== activeClient || this.lldpStopPending || this.accessGeneration !== access) return;
              page = JSON.parse(util.TextDecoder.create('utf-8').decodeWithStream(new Uint8Array(response.characteristicValue))) as LldpPage;
            }
            if (this.client !== activeClient || this.lldpStopPending || this.accessGeneration !== access) return;
            if (page.error || page.listen_error) throw new Error('板端读取或监听失败 ' + (page.error || page.listen_error));
            listening = page.listening || false; this.lldpListening = listening;
            if (!Number.isInteger(page.count) || page.count < 0 || page.count > 8 ||
              !Number.isInteger(page.generation) || page.generation < 0 ||
              (generation !== -1 && count !== page.count)) throw new Error('邻居数量或版本无效');
            if ((field || offset) && (row.source !== (page.source || '') || row.protocol !== (page.protocol || 'LLDP'))) {
              throw new Error('邻居来源已变化，请重新读取');
            }
            if (generation !== -1 && generation !== page.generation) throw new Error('邻居公告已变化，请重新读取');
            generation = page.generation; count = Math.min(8, page.count); evicted = page.evicted;
            if (!count) break;
            row.protocol = page.protocol || 'LLDP';
            row.management = page.management_ipv4 || '';
            if (!field && !offset) row.managementV6 = page.management_ipv6 || '';
            row.capabilities = page.capabilities || 0; row.enabled = page.enabled_capabilities || 0;
            if (page.field !== field || typeof page.value !== 'string') throw new Error('邻居字段响应无效');
            value += page.value;
            const next = page.next ?? 0;
            if (!Number.isInteger(next) || next < 0 || next > 255 ||
              (next !== 0 && (next <= offset || next !== value.length))) throw new Error('邻居字段分页无效');
            offset = next;
            row.source = page.source || ''; row.age = page.age_ms || 0; row.remaining = page.remaining_ms || 0;
            row.truncated = row.truncated || (page.source_truncated ?? page.truncated ?? false);
          } while (offset);
          if (!count) break;
          row.fields.push(value);
        }
        if (count) rows.push(row);
      }
      this.lldpNetwork = this.networkIdentity;
      this.lldpRows = rows; this.lldpReadAt = new Date().toISOString();
      this.lldpMessage = new Date().toLocaleTimeString() + ' · ' + rows.length + ' 个邻居' + (listening ? ' · 正在监听' : ' · 监听未运行') + (evicted ? ' · 曾达到容量并淘汰 ' + evicted + ' 条' : '');
    } catch (err) {
      if (this.client !== activeClient || this.accessGeneration !== access) return;
      this.lldpRows = []; this.lldpReadAt = '未读取'; this.lldpNetwork = '';
      this.lldpMessage = '读取未完成：' + String(err);
    }
    finally {
      if (this.client !== activeClient) return;
      const stop = this.lldpStopPending;
      this.lldpStopPending = false;
      this.lldpBusy = false;
      this.reading = false;
      if (stop && this.accessGeneration === access) await this.controlLldp(false);
      if (this.client === activeClient) this.startRefresh();
    }
  }

  private async neighborRequest(body: string): Promise<LldpPage> {
    const client = this.client;
    if (!client) throw new Error('蓝牙未连接');
    const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x18, body);
    if (this.client !== client) throw new Error('连接已变化');
    if (reply.status !== 0) throw new Error(reply.status === 3 ? '请关闭热点或等待其他任务结束' :
      '邻居命令失败，状态 ' + reply.status);
    const page = JSON.parse(reply.payload) as LldpPage;
    if (typeof page.listening !== 'boolean') throw new Error('监听状态无效');
    return page;
  }

  private identitySource(tool: string, target: string): ResultSource | undefined {
    const network: string = this.ip + '/' + this.subnetMask + ' gw=' + this.gateway;
    return this.resultSources.find((row: ResultSource): boolean => {
      if (row.tool !== tool || row.accessGeneration !== this.accessGeneration || row.network !== network) return false;
      const sourceIp = row.target.trim().split(' ')[0].split(':')[0];
      try { return this.ipBytes(sourceIp).join('.') === target; }
      catch (err) { return false; }
    });
  }

  private declaredBrands(text: string): string[] {
    const hits = text.match(/\b(cisco|huawei|h3c|mikrotik|ubiquiti|netgear|tp[ -]?link|tapo|vigi|d-link|aruba|juniper|ruijie|hikvision|dahua)\b|海康威视|普联技术|浙江大华/gi) ?? [];
    const brands: Set<string> = new Set();
    for (const hit of hits) {
      let brand = hit.toUpperCase();
      if (brand === '海康威视') brand = 'HIKVISION';
      if (brand === '普联技术' || brand === 'TPLINK' || brand === 'TP LINK' || brand === 'TAPO' || brand === 'VIGI') brand = 'TP-LINK';
      if (brand === '浙江大华') brand = 'DAHUA';
      brands.add(brand);
    }
    return Array.from(brands);
  }

  private async readIdentity(): Promise<void> {
    const client = this.client;
    const generation = this.accessGeneration;
    if (!client || this.reading || this.foregroundBusy()) return;
    const input = this.deviceIp;
    this.identifyTarget = input;
    this.identifyAccess = generation;
    this.identifyText = '';
    this.reading = true;
    try {
      const target = this.ipBytes(input.trim()).join('.');
      const reply = await this.unifiedTransport.request(client, () => this.client === client && this.accessGeneration === generation,
        0x13, JSON.stringify({ ip: target }));
      if (this.client !== client || this.accessGeneration !== generation || this.deviceIp !== input) return;
      if (reply.status === 2) return;
      if (reply.status !== 0) throw new Error('板端返回状态 ' + reply.status);
      const data = JSON.parse(reply.payload) as IdentifyReply;
      if (data.ip !== target || !data.evidence) throw new Error('设备证据回执无效');
      this.identifyText = this.describeIdentity(data.evidence) + (data.details_limited === true ? '\n部分证据因回执容量省略' : '');
    } catch (err) {
      if (this.client === client && this.accessGeneration === generation && this.deviceIp === input) {
        this.identifyText = '';
        this.notice = '板端识别读取失败：' + String(err);
      }
    } finally {
      if (this.client === client) this.reading = false;
    }
  }

  private describeIdentity(evidence: IdentifyEvidence): string {
    const brands: Map<string, string[]> = new Map();
    const lines: string[] = [];
    if (typeof evidence.mac === 'string' && /^([0-9a-f]{2}:){5}[0-9a-f]{2}$/i.test(evidence.mac)) {
      const vendor = macIdentity(evidence.mac, this.ouiVendors);
      lines.push('ARP MAC：' + evidence.mac, vendor);
      const brand = this.declaredBrands(vendor)[0];
      if (brand && (brand !== 'DAHUA' || /zhejiang dahua|浙江大华/i.test(vendor))) brands.set(brand, ['MAC 前缀']);
    }
    if (evidence.http) {
      const title = typeof evidence.http.title === 'string' ? evidence.http.title : '';
      const server = typeof evidence.http.server === 'string' ? evidence.http.server : '';
      if (title) lines.push('HTTP 标题：' + title);
      if (server) lines.push('HTTP Server：' + server);
      for (const brand of this.declaredBrands(title + ' ' + server)) {
        brands.set(brand, (brands.get(brand) ?? []).concat(['HTTP']));
      }
    }
    if (typeof evidence.sys_descr === 'string' && evidence.sys_descr) {
      lines.push('SNMP 描述：' + evidence.sys_descr);
      const model = /\bmodel\s*[:=]\s*([a-z0-9_.-]+)/i.exec(evidence.sys_descr);
      if (model && model[1].length <= 64) lines.push('SNMP 声明型号：' + model[1]);
      for (const brand of this.declaredBrands(evidence.sys_descr)) {
        brands.set(brand, (brands.get(brand) ?? []).concat(['SNMP 描述']));
      }
    }
    if (Array.isArray(evidence.open_ports)) {
      const ports = evidence.open_ports.filter((port: number) => Number.isInteger(port) && port > 0 && port <= 65535);
      if (ports.length) lines.push('开放端口：' + ports.join('、'));
    }
    const candidates: string[] = [];
    brands.forEach((sources: string[], brand: string) => candidates.push(brand + '（' + sources.join('、') + '）'));
    lines.unshift(candidates.length > 1 ? '品牌证据不一致：' + candidates.join(' / ') :
      candidates.length === 1 ? '品牌候选：' + candidates[0] : '品牌未知');
    return lines.join('\n');
  }

  private deviceEvidence(summaryOnly: boolean = false): string {
    const input: string = this.deviceIp.trim();
    if (!input) return summaryOnly ? '' : '请点选 ARP 设备或填写档案管理 IP。';
    let target: string;
    try { target = this.ipBytes(input).join('.'); }
    catch (err) { return summaryOnly ? '' : '请输入有效的 IPv4 地址后查看设备证据。'; }
    const age = Date.now() - this.lastRead;
    if (!this.bluetoothConnected || !this.networkIdentity || this.leaseReadPending || this.link !== '已获取地址' ||
      !this.lastRead || age < 0 || age > 15000) {
      return summaryOnly ? '' : '目标：' + target + '\n等待取得当前网络状态后查看设备证据。';
    }
    const lines: string[] = ['目标：' + target];
    const brands: Map<string, string[]> = new Map();
    const host = this.scanGenerationAtStart === this.accessGeneration && this.scanSourceNetwork === this.networkIdentity ? this.scanRows.find((row: ScanRow): boolean => row.ip === target) : undefined;
    if (host) {
      const vendor = macIdentity(host.mac, this.ouiVendors);
      lines.push('ARP MAC：' + host.mac, vendor);
      const brand = this.declaredBrands(vendor)[0];
      // The OUI table also includes a Dahua scale manufacturer.
      if (brand && (brand !== 'DAHUA' || /\bzhejiang dahua\b|浙江大华/i.test(vendor))) {
        brands.set(brand, ['MAC 前缀']);
      }
    }
    else lines.push('当前网段未保留此目标的 ARP 记录。');
    const ports = this.identitySource('TCP', target);
    if (ports) {
      lines.push('端口证据 · ' + ports.started, this.portMessage);
      for (const row of this.portRows) if (row.status === 1) lines.push(this.portLabel(row));
    }
    const http = this.identitySource('HTTP', target);
    if (http) {
      lines.push('HTTP 证据 · ' + http.started, this.httpMessage, this.httpResult || '尚无响应信息');
      for (const brand of this.declaredBrands(this.httpIdentityText || '')) {
        brands.set(brand, (brands.get(brand) ?? []).concat(['HTTP']));
      }
    }
    const snmp = this.identitySource('SNMP', target);
    if (snmp) {
      lines.push('SNMP 证据 · ' + snmp.started, this.snmpMessage);
      for (const row of this.snmpRows) {
        if (row.oid === '1.3.6.1.2.1.1.1.0' || row.oid === '1.3.6.1.2.1.1.5.0') {
          const value = this.snmpValueText(row);
          lines.push(row.oid + '：' + value);
          if (row.oid === '1.3.6.1.2.1.1.1.0' && row.type === 4 && !row.truncated) {
            for (const brand of this.declaredBrands(value)) {
              const sources = brands.get(brand) ?? [];
              if (!sources.includes('SNMP 描述')) brands.set(brand, sources.concat(['SNMP 描述']));
            }
            const model = /\bmodel\s*[:=]\s*([a-z0-9_.-]+)/i.exec(value);
            if (model && model[1].length <= 64) lines.push('SNMP 声明型号：' + model[1]);
          }
        }
      }
    }
    const candidates: string[] = [];
    brands.forEach((sources: string[], brand: string) => candidates.push(brand + '（' + sources.join('、') + '）'));
    const summary = candidates.length ? (candidates.length > 1 ? '品牌证据不一致：' : '品牌候选：') + candidates.join(' / ') : '';
    if (summaryOnly) return summary ? target + ' · ' + summary : '';
    if (summary) lines.splice(1, 0, summary);
    if (!ports && !http && !snmp) lines.push('尚无同目标、同网段的端口/HTTP/SNMP 证据，请从工具页执行探测。');
    return lines.join('\n');
  }

  private captureSource(tool: string, target: string): ResultSource {
    return { tool: tool, target: target, network: this.ip + '/' + this.subnetMask + ' gw=' + this.gateway, started: new Date().toISOString(), accessGeneration: this.accessGeneration };
  }

  private recordSource(source: ResultSource): void {
    this.resultSources = this.resultSources.filter((row: ResultSource): boolean => row.tool !== source.tool).concat([source]);
  }

  private interfaceReportLines(): string[] {
    const metrics: string[] = [];
    const bridgeMetrics: string[] = [];
    const vlanMetrics: string[] = [];
    const sharedIndex = bridgeWalkRoot(2);
    const hasVlanMetrics = [0, 1, 2].some((column: number): boolean =>
      this.interfaceWalkTimes.has(vlanBridgeRoot(column)));
    this.interfaceWalkTimes.forEach((time: string, column: string) => {
      const line = '指标 ' + column + ' · 读取结束 ' + time;
      if (column.startsWith('1.3.6.1.2.1.17.7.') || (column === sharedIndex && hasVlanMetrics)) {
        vlanMetrics.push(line);
      } else if (column.startsWith('1.3.6.1.2.1.17.')) {
        bridgeMetrics.push(line);
      } else {
        metrics.push(line);
      }
    });
    const lines: string[] = [];
    const snmpSource = this.resultSources.find((row: ResultSource): boolean => row.tool === 'SNMP');
    const source = this.interfaceWalkScope || (snmpSource ? snmpSource.network + '/' + snmpSource.target : '未知');
    if (metrics.length || this.interfaceRows.length) {
      lines.push('', 'SNMP 接口汇总', '来源网络与目标：' + source, ...metrics);
      for (const row of this.interfaceRows) lines.push(JSON.stringify(row));
    }
    if (bridgeMetrics.length || this.bridgeRows.length) {
      lines.push('', 'BRIDGE-MIB 桥端口与 MAC 表', '来源网络与目标：' + source, ...bridgeMetrics);
      lines.push('已读列 ' + bridgeMetrics.length + '/3 · ' + this.bridgeRows.length + ' 条映射');
      for (const row of this.bridgeRows) {
        lines.push(row.mac + ' · 桥端口 ' + row.port + ' · ifIndex ' + (row.index || '未读取') +
          ' · 状态 ' + (row.status || '未读取'));
      }
    }
    if (vlanMetrics.length || this.vlanBridgeRows.length) {
      lines.push('', 'Q-BRIDGE-MIB 跨 VLAN MAC 表', '来源网络与目标：' + source, ...vlanMetrics);
      lines.push('已读列 ' + vlanMetrics.length + '/4 · ' + this.vlanBridgeRows.length + ' 条映射');
      for (const row of this.vlanBridgeRows) {
        lines.push(row.bridge.mac + ' · FDB ' + row.fdb + ' · VLAN ' + (row.vlan || '未读取') +
          ' · 桥端口 ' + row.bridge.port + ' · ifIndex ' + (row.bridge.index || '未读取') +
          ' · 状态 ' + (row.bridge.status || '未读取'));
      }
    }
    if (bridgeMetrics.length || vlanMetrics.length || this.bridgeRows.length || this.vlanBridgeRows.length) {
      lines.push('MAC 表记录的是交换机学习到的路径，桥端口可能是上联口。共享 FDB 会关联多个 VLAN。');
    }
    return lines;
  }

  private accessLabel(generation: number): string {
    if (!Number.isInteger(generation) || generation < 0) return '接入归属未知';
    return this.bluetoothConnected && generation === this.accessGeneration ? '本次接入' : '此前接入';
  }

  private networkToolSourceLabel(): string {
    const source = this.resultSources.find((row: ResultSource): boolean => row.tool === '网络工具');
    if (!source) return '';
    return this.accessLabel(source.accessGeneration ?? -1) + ' · ' + source.target + '\n' +
      source.network + ' · ' + source.started;
  }

  private offerPortLines(): string[] {
    if (!this.bluetoothConnected || this.dhcpGeneration !== this.accessGeneration) {
      return ['当前无法关联端口，请连接探针后重新收集 Offer。'];
    }
    const sources = new Set<string>();
    for (const offer of this.dhcpRows) {
      const mac = (offer.source_mac || '').toUpperCase();
      if (/^([0-9A-F]{2}:){5}[0-9A-F]{2}$/.test(mac) && mac !== '00:00:00:00:00:00' &&
        (parseInt(mac.slice(0, 2), 16) & 1) === 0) sources.add(mac);
    }
    if (!sources.size) return ['Offer 缺少可用的帧来源 MAC，无法关联交换机端口。'];
    const roots: string[] = [bridgeWalkRoot(0), bridgeWalkRoot(1), vlanBridgeRoot(1), vlanBridgeRoot(2)];
    if (this.interfaceGeneration !== this.accessGeneration || !this.interfaceWalkScope ||
      !roots.some((key: string): boolean => this.interfaceWalkTimes.has(key))) {
      return ['本次接入尚未读取 MAC 表。请在 SNMP 中选择“读取桥端口与 MAC 表”或“读取跨 VLAN 的 MAC 表”。'];
    }
    const incomplete = roots.some((key: string): boolean => (this.interfaceWalkTimes.get(key) || '').includes('达到上限')) ||
      this.interfaceWalkTimes.has(roots[0]) !== this.interfaceWalkTimes.has(roots[1]) ||
      this.interfaceWalkTimes.has(roots[2]) !== this.interfaceWalkTimes.has(roots[3]);
    const found = new Set<string>();
    const excluded = new Set<string>();
    const matches: string[] = [];
    const include = (bridge: BridgeRow, context: string, root: string): void => {
      const mac = bridge.mac.toUpperCase();
      if (!sources.has(mac)) return;
      if (bridge.status !== '已学习并用于转发' || !/^[1-9][0-9]{0,4}$/.test(bridge.port) || Number(bridge.port) > 65535) {
        excluded.add(mac);
        return;
      }
      found.add(mac);
      matches.push(mac + ' → 桥端口 ' + bridge.port + ' · ifIndex ' + (bridge.index || '未读取') +
        context + ' · 表项读取时间 ' + (this.interfaceWalkTimes.get(root) || '未知'));
    };
    for (const row of this.bridgeRows) include(row, '', bridgeWalkRoot(0));
    for (const row of this.vlanBridgeRows) {
      include(row.bridge, ' · FDB ' + row.fdb + ' · VLAN ' + (row.vlan || '未读取'), vlanBridgeRoot(1));
    }
    const lines: string[] = ['交换机 MAC 表核对 · ' + this.interfaceWalkScope, ...matches];
    if (incomplete) lines.push('端口或状态列读取不完整，以下结论仅覆盖已读表项。');
    sources.forEach((mac: string) => {
      if (found.has(mac)) return;
      lines.push(mac + (excluded.has(mac) ? ' · 已找到记录，未确认有效的已学习端口' :
        incomplete ? ' · 已读部分未匹配，请补全 MAC 表' : ' · 已读 MAC 表中未匹配，请核对交换机和 VLAN'));
    });
    if (matches.length) lines.push('桥端口可能通往下级交换机或中继。请对照交换机面板端口和布线记录确认房间。');
    return lines;
  }

  private useOfferSourceForBridge(row: DhcpPage): void {
    if (this.foregroundBusy() || !this.bluetoothConnected || this.dhcpGeneration !== this.accessGeneration) return;
    const mac = (row.source_mac || '').toUpperCase();
    try { parseUnicastMac(mac); } catch (err) {
      this.dhcpMessage = '该 Offer 没有可用于定位的帧来源 MAC。';
      return;
    }
    this.updateBridgeMac(mac);
    this.snmpMessage = '已填入 Offer 帧源 MAC。请核对交换机地址后查询桥端口。';
    this.selectedPage = 3;
    this.selectedTool = 4;
    this.showToolMenu = false;
    this.pageScrollers[3].scrollTo({ xOffset: 0, yOffset: 0 });
  }

  private async readSnooping(): Promise<void> {
    if (!this.dhcpOrigin || this.dhcpGeneration !== this.accessGeneration || this.reading || this.foregroundBusy()) return;
    const statusOid = this.snoopingStatusOid.trim();
    const counterOid = this.snoopingCounterOid.trim();
    if ((!statusOid && !counterOid) || (statusOid && statusOid === counterOid)) {
      this.snmpMessage = '请填写状态或丢弃计数 OID，两者必须不同';
      return;
    }
    const request: SnoopingRead = { ip: this.snoopingIp.trim(), statusOid: statusOid, counterOid: counterOid,
      origin: this.dhcpOrigin, generation: this.accessGeneration, time: new Date().toISOString() };
    this.snoopingResult = '';
    await this.beginSnmp(false, '', false, request);
  }

  private formatSnooping(query: SnoopingRead, rows: SnmpRow[]): string {
    const status = rows.find(row => row.oid === query.statusOid && row.type === 2 && !row.hex && !row.truncated && /^-?\d+$/.test(row.value));
    const counter = rows.find(row => row.oid === query.counterOid && (row.type === 65 || row.type === 70) &&
      !row.hex && !row.truncated && /^\d+$/.test(row.value));
    let value = status?.value ?? '未读取';
    if (status && query.statusOid === '1.3.6.1.4.1.11863.6.27.1.1.1.0') {
      value = status.value === '1' ? '启用' : status.value === '0' ? '停用' : '未知枚举 ' + status.value;
    }
    return '交换机 SNMP · ' + query.ip + ' · ' + query.time + '\n状态：' + value +
      (query.statusOid ? ' · ' + query.statusOid : '') + '\n丢弃计数：' + (counter?.value ?? '未读取') +
      (query.counterOid ? ' · ' + query.counterOid : '');
  }

  private offerSummary(): string {
    if (!this.dhcpRows.length) return this.accessLabel(this.dhcpGeneration) + ' · 暂无 Offer 明细';
    const groups: Map<string, string[]> = new Map();
    const servers: Set<string> = new Set();
    const gatewaysBySource: Map<string, Set<string>> = new Map();
    let missing = 0;
    this.dhcpRows.forEach((row: DhcpPage) => {
      if (row.server && row.server !== '0.0.0.0') servers.add(row.server);
      const gateway = row.gateway || '';
      if (!gateway || gateway === '0.0.0.0') { missing++; return; }
      const sources: string[] = groups.get(gateway) || [];
      sources.push((row.server || '未提供') + ' / ' + (row.source_mac || '未提供'));
      groups.set(gateway, sources);
      const mac = (row.source_mac || '').toUpperCase();
      try { parseUnicastMac(mac); } catch (err) { return; }
      const advertised = gatewaysBySource.get(mac) ?? new Set<string>();
      advertised.add(gateway);
      gatewaysBySource.set(mac, advertised);
    });
    const lines: string[] = [this.accessLabel(this.dhcpGeneration) + ' · 已观察到 ' + groups.size + ' 个不同的首选网关'];
    lines.push('观察到 ' + servers.size + ' 个不同的 DHCP 服务器标识');
    groups.forEach((sources: string[], gateway: string) => {
      lines.push(gateway + ' ← ' + sources.join('、'));
    });
    if (missing) lines.push(missing + ' 条 Offer 未提供网关');
    gatewaysBySource.forEach((gateways: Set<string>, mac: string) => {
      if (gateways.size > 1) lines.push('同一帧来源 ' + mac + ' 对应多个提议网关：' + Array.from(gateways).join('、'));
    });
    const age = Date.now() - this.lastRead;
    if (groups.size && this.bluetoothConnected && this.dhcpGeneration === this.accessGeneration &&
      this.link === '已获取地址' && !this.leaseReadPending && this.lastRead && age >= 0 && age <= 15000 &&
      this.gateway && this.gateway !== '0.0.0.0') {
      const different: string[] = [];
      groups.forEach((_sources: string[], gateway: string) => {
        if (gateway !== this.gateway) different.push(gateway);
      });
      if (different.length) {
        lines.push('探针当前网关：' + this.gateway + '；不同的提议网关：' + different.join('、'));
      }
    }
    if (groups.size > 1) lines.push('不同 Offer 提议的网关不一致。请核对预期网关及交换机端口，帧来源可能是中继。');
    lines.push(...this.offerPortLines());
    return lines.join('\n');
  }

  private reportHeader(): string {
    const networkAge = Date.now() - this.lastRead;
    const identitySummary = this.deviceEvidence(true);
    const addressStatus = !this.bluetoothConnected || !this.lastRead || networkAge < 0 || networkAge > 15000 ?
      '无当前读数，以下为界面保留值' : this.leaseReadPending || this.link === '正在确认地址' ?
        '正在确认，以下为暂存值' : this.link === '已获取地址' ? '已确认' : '尚未获得地址';
    const lines: string[] = [
      '网迹侦探 TraceLan · 诊断报告',
      '导出时间：' + new Date().toISOString(),
      '最近网络读取：' + this.updated,
      '网络数据年龄：' + (this.lastRead && networkAge >= 0 ? Math.floor(networkAge / 1000) + ' 秒' : '未知'),
      '连接状态：' + this.phase,
      '说明：本报告汇总界面保留的最近结果，各工具可能来自不同时间或网络；进行中、取消和中止结果不完整。',
      '不包含终端输入输出、密码、SNMP 团体字和 HTTP 路径。',
      '', '任务来源（最近一次成功提交；结果状态见对应章节）',
      ...this.resultSources.map((row: ResultSource): string => JSON.stringify({
        tool: row.tool, target: row.target, network: row.network, started: row.started,
        access: row.accessGeneration === undefined ? '接入归属未知' :
          row.accessGeneration === this.accessGeneration ? '本次接入' : '此前接入'
      })),
      ...(identitySummary ? ['', '当前档案品牌线索', identitySummary] : []),
      '', '网络信息', '地址状态：' + addressStatus,
      'IP：' + this.ip, '掩码：' + this.subnetMask, '网关：' + this.gateway,
      'DNS：' + this.dnsAddress, '以太网：' + this.link, this.netDetails, '', '探针以太网流量计数', this.trafficDetails, '从板子启动累计，包含探测和热点转发；不是交换机全网统计，也不包含硬件丢弃的帧。',
      '', '基础体检', '网关：' + this.gatewayTest, 'DNS：' + this.dnsTest, '外网：' + this.internetTest, '检测耗时（非RTT）：' + [this.gatewayElapsed, this.dnsElapsed, this.internetElapsed].map((value: string) => value || '未提供').join(' / '),
      '', '手动网络体检', this.managementOrigin, this.managementMessage, ...this.managementRows.map((row: ManagementPage): string => managementLabel(row)), '排查提示（推测）：' + managementInference(this.managementRows), '未响应不能单独证明离线；拒绝/重置连接与端口开放是不同事实。',
      '', 'ARP 扫描', this.accessLabel(this.scanGenerationAtStart), this.scanMessage, this.ouiVersion,
      '扫描范围：' + this.scanSourceStart + ' - ' + this.scanSourceEnd,
      '完整扫描：' + this.scanComplete,
      ...this.scanRows.map((row: ScanRow): string => row.ip + ' ' + row.mac + ' ' + macIdentity(row.mac, this.ouiVendors)),
      '', '指定 Ping', this.pingMessage, this.pingStats,
      '', 'TCP 端口体检', this.portMessage,
      ...this.portRows.map((row: PortRow): string => this.portLabel(row)),
      '', '批量 Ping', this.batchMessage,
      ...this.batchRows.map((row: BatchRow): string => row.ip + ' ' + row.ms + ' ms'),
      '', 'HTTP/HTTPS', this.httpMessage,
      '响应内容和 URL 未导出，避免带入页面或路径中的凭据。',
      '', 'PTR / NetBIOS / WOL / NTP', this.networkToolSourceLabel(), this.networkToolMessage, this.networkToolResult,
      '', 'SNMP', this.snmpMessage,
      ...this.interfaceReportLines(),
      ...this.snmpRows.map((row: SnmpRow): string => JSON.stringify(row)),
      '', 'SSDP', this.ssdpMessage,
      ...this.ssdpRows.map((row: SsdpRow): string => row.ip + ' ' + row.service + (row.truncated ? ' [截断]' : '')),
      '', 'mDNS', this.mdnsMessage,
      ...this.mdnsRows.map((row: MdnsRow): string => row.service + ' ' + row.hostname + ' ' + row.addresses + ':' + row.port + (row.truncated ? ' [截断]' : '')),
      '', 'MTU 探测', this.mtuOrigin ? this.accessLabel(this.mtuGeneration) + ' · ' + this.mtuOrigin : '', this.mtuMessage, this.mtuSummary,
      '', 'Traceroute', this.traceOrigin ? this.accessLabel(this.traceGeneration) + ' · ' + this.traceOrigin : '', this.traceMessage,
      ...this.traceRows.map((row: TracePage): string => JSON.stringify(row)),
      '' , 'DHCP Offer 探测', this.dhcpOrigin, this.dhcpMessage, this.dhcpOrigin ? this.offerSummary() : '尚无采样记录',
      ...this.dhcpRows.map((row: DhcpPage): string => JSON.stringify(row)),
      ...(this.dhcpOrigin && this.snoopingResult ? [this.snoopingResult] : []),
      ...(this.dhcpOrigin && this.dhcpSwitchNote?.trim() ?
        ['交换机侧核对（现场填写）', this.dhcpSwitchNote.trim().slice(0, 512)] : []),
      'Offer 为服务器提议，探针未应用这些地址。收到了哪些 Offer 只反映对应探测时段和接入口的结果。DHCP snooping 配置需在交换机核对。',
      '', 'LLDP / CDP 邻居快照', '读取时间：' + this.lldpReadAt, '来源网络：' + (this.lldpNetwork || '未确认'), this.lldpMessage,
      '年龄与剩余TTL均为读取时值，导出不代表邻居仍在线。',
      ...this.lldpRows.map((row: LldpRow): string => JSON.stringify(row)),
      '', '网络配置操作', this.configMessage,
      '', '已保存接入快照（最多 200 条）'
    ];
    return lines.join('\n') + '\n';
  }

  private reportFooter(): string {
    const lines: string[] = [
      '', '快照差异', this.snapshotDiff,
      '', '结束：未响应不等于离线，开放端口不等于已确认服务类型。'
    ];
    return lines.join('\n') + '\n';
  }

  private async exportReport(): Promise<void> {
    await this.exportText(false);
  }

  private async writeExport(fd: number, bytes: Uint8Array): Promise<void> {
    let offset: number = 0;
    while (offset < bytes.length) {
      const chunk = bytes.slice(offset, offset + 16384);
      const written = await fileIo.write(fd, chunk.buffer as ArrayBuffer);
      if (!Number.isInteger(written) || written <= 0 || written > chunk.length) throw new Error('文件写入未完成');
      offset += written;
    }
  }

  private async exportText(devices: boolean): Promise<void> {
    if (this.exportBusy) return;
    this.exportBusy = true;
    this.exportMessage = '';
    let openedFile: boolean = false;
    let count: number = 0;
    try {
      const encoder = new util.TextEncoder();
      const report = devices ? '' : this.reportHeader();
      const footer = devices ? '' : this.reportFooter();
      // Capture immutable field values before the picker; encode only one snapshot at a time.
      const snapshots: NetworkSnapshot[] = devices ? [] : this.historyRows.map((row: NetworkSnapshot): NetworkSnapshot => {
        return { id: row.id, created: row.created, ip: row.ip, mask: row.mask, gateway: row.gateway,
          dns: row.dns, hosts: row.hosts, note: row.note, scanStart: row.scanStart, scanEnd: row.scanEnd,
          scanComplete: row.scanComplete, accessRecord: row.accessRecord };
      });
      const context = this.getUIContext().getHostContext() as common.UIAbilityContext;
      if (devices) await this.localStore.open(context);
      const dialog = new picker.DocumentViewPicker(context);
      const prefix = devices ? 'TraceLan-Devices-' : 'TraceLan-';
      const paths = await dialog.save({ newFileNames: [prefix + Date.now() + '.txt'], fileSuffixChoices: ['文本文件|.txt'] });
      if (!paths.length) { this.exportMessage = '已取消导出'; return; }
      const file: fileIo.File = await fileIo.open(paths[0], fileIo.OpenMode.READ_WRITE | fileIo.OpenMode.TRUNC);
      openedFile = true;
      try {
        if (devices) {
          await this.writeExport(file.fd, encoder.encodeInto('网迹侦探 · 全部设备档案（每行一条 JSON）\n'));
          await this.localStore.visitDevices(false, -1, async (batch: DeviceRecord[]): Promise<void> => {
            const lines = batch.map((row: DeviceRecord): string => {
              const entry: DeviceRecord = { id: row.id, ip: row.ip, port: row.port, name: row.name,
                note: row.note, favorite: row.favorite, checkedAt: row.checkedAt,
                checkedNetwork: row.checkedNetwork, checkedSummary: row.checkedSummary };
              return JSON.stringify(entry);
            });
            await this.writeExport(file.fd, encoder.encodeInto(lines.join('\n') + '\n'));
            count += batch.length;
            this.exportMessage = '已写入 ' + count + ' 条设备档案';
          });
          await this.writeExport(file.fd, encoder.encodeInto('共 ' + count + ' 条设备档案\n'));
        } else {
          await this.writeExport(file.fd, encoder.encodeInto(report));
          for (let index = 0; index < snapshots.length; index++) {
            await this.writeExport(file.fd, encoder.encodeInto(JSON.stringify(snapshots[index]) + '\n'));
            if ((index + 1) % 10 === 0) this.exportMessage = '已写入快照 ' + (index + 1) + ' / ' + snapshots.length;
          }
          await this.writeExport(file.fd, encoder.encodeInto(footer));
        }
      } finally { await fileIo.close(file); }
      this.exportMessage = devices ? '已导出 ' + count + ' 条设备档案' : '报告已保存';
    } catch (err) {
      this.exportMessage = '导出未完成：' + String(err) +
        (openedFile ? '。目标文件可能不完整，请重新导出。' : '');
    }
    finally { this.exportBusy = false; }
  }

  private async readBoardHistory(): Promise<void> {
    const client = this.client;
    if (!client || this.boardBusy) return;
    if (this.reading || this.foregroundBusy()) {
      this.boardMessage = '正在执行其他操作，请稍后再读';
      return;
    }
    this.boardRows = [];
    if (!this.boardTransportReady) {
      this.boardMessage = '请先刷新总览，旧固件可能不支持读取';
      return;
    }
    this.boardBusy = true;
    this.reading = true;
    this.boardMessage = '正在读取探针记录';
    try {
      const reply = await this.unifiedTransport.request(client, () => this.client === client, 0x0b, '{"n":8}');
      if (this.client !== client) return;
      if (reply.status === 2 || (reply.status === 1 && reply.payload === '{"error":"expected_empty_object"}')) {
        this.boardMessage = '当前固件不支持读取，手机历史仍可查看';
        return;
      }
      if (reply.status !== 0) throw new Error('状态码 ' + reply.status);
      this.boardRows = boardAccessRows(reply.payload);
      this.boardMessage = this.boardRows.length ? '最近 ' + this.boardRows.length + ' 条 · 最新在前' : '本次连接尚无有效地址记录';
    } catch (err) {
      if (this.client === client) this.boardMessage = '读取失败 · ' + String(err);
    } finally {
      if (this.client === client) { this.boardBusy = false; this.reading = false; }
    }
  }

  private updateHistoryRows(rows: NetworkSnapshot[]): void {
    this.historyRows = rows;
    this.filterHistory(false);
    if (this.comparisonRecord >= 0 &&
      (!rows.some(row => row.id === this.comparisonRecord) ||
        (this.comparisonBaseline >= 0 && !rows.some(row => row.id === this.comparisonBaseline)))) {
      this.comparisonRecord = -1;
      this.comparisonBaseline = -1;
      this.snapshotDiff = '';
    }
  }

  private filterHistory(reset: boolean = true): void {
    const query = (this.historyQuery || '').trim().toLowerCase();
    this.visibleHistory = this.historyRows.filter((row: NetworkSnapshot): boolean => {
      if (this.accessHistoryOnly && !row.accessRecord) return false;
      if (this.completeHistoryOnly && !row.scanComplete) return false;
      return !query || [row.ip, row.gateway, row.dns, row.scanStart, row.scanEnd, row.note]
        .some((value: string): boolean => (value || '').toLowerCase().includes(query));
    });
    if (reset) this.historyLimit = 20;
    if (!this.visibleHistory.some((row: NetworkSnapshot): boolean => row.id === this.expandedHistory)) {
      this.expandedHistory = -1;
    }
  }

  private toggleHistory(row: NetworkSnapshot): void {
    this.savedHosts = [];
    this.savedHostQuery = '';
    this.savedHostLimit = 10;
    this.savedHostNotice = '';
    if (this.expandedHistory === row.id) {
      this.expandedHistory = -1;
      return;
    }
    this.expandedHistory = row.id;
    if (!row.scanStart && !row.scanEnd && !row.scanComplete) {
      this.savedHostNotice = '这条接入记录没有扫描范围，无法核对设备列表。';
      return;
    }
    try {
      const devices: HostIdentity[] = [];
      snapshotHosts(row).forEach((mac: string, ip: string) => devices.push({ ip: ip, mac: mac }));
      this.savedHosts = devices;
      this.savedHostNotice = (row.scanComplete ? '完整扫描' : '部分结果') + ' · ' + devices.length +
        ' 条记录\n' + row.scanStart + ' – ' + row.scanEnd;
    } catch (err) {
      this.savedHostNotice = '设备记录无法读取，请核对扫描范围和保存的数据。';
    }
  }

  private matchingSavedHosts(): HostIdentity[] {
    const term = this.savedHostQuery.trim().toUpperCase();
    const mac = /^[0-9A-F]{4}(\.[0-9A-F]{4}){2}$/.test(term) ?
      term.replace(/\./g, '') : term.replace(/[:-]/g, '');
    return this.savedHosts.filter((host: HostIdentity): boolean =>
      !term || host.ip.includes(term) || (mac.length > 0 && host.mac.replace(/:/g, '').includes(mac)));
  }

  private async saveSnapshot(automatic: boolean = false): Promise<void> {
    if (this.leaseReadPending) {
      if (!automatic) this.storageMessage = '正在读取 DHCP 租约，请在总览更新后保存';
      return;
    }
    if (!automatic && this.reading) { this.storageMessage = '正在读取状态，请稍后保存'; return; }
    if (this.historyBusy) { if (!automatic) this.storageMessage = '正在保存，请稍后'; return; }
    this.historyBusy = true;
    const client = this.client;
    const network = this.networkIdentity;
    const generation = this.accessGeneration;
    let scanConfirmation = false;
    let saved = false;
    try {
      const age = Date.now() - this.lastRead;
      if (!this.client || this.link !== '已获取地址' || !this.lastRead || age < 0 || age > 15000) {
        throw new Error('请先连接并读取有效网络信息');
      }
      subnetInfo(this.ip, this.subnetMask);
      const validScan: boolean = !automatic && !this.scanActive && this.scanSourceNetwork.length > 0 &&
        this.scanGenerationAtStart === this.accessGeneration && this.scanSourceNetwork === this.networkIdentity;
      const pending = automatic && this.pendingScans?.length ? this.pendingScans[0] : undefined;
      if (pending && pending.generation !== generation) {
        this.pendingScans.shift();
        return;
      }
      const snapshot: NetworkSnapshot = { id: 0, accessRecord: automatic && !this.connectionRecorded, created: pending ? pending.created : Date.now(), ip: this.ip, mask: this.subnetMask, gateway: this.gateway, dns: this.dnsAddress, hosts: JSON.stringify(validScan ? this.scanRows : []), note: automatic ? '自动接入记录' : this.snapshotNote, scanStart: validScan ? this.scanSourceStart : '', scanEnd: validScan ? this.scanSourceEnd : '', scanComplete: validScan && this.scanComplete };
      await this.localStore.open(this.getUIContext().getHostContext() as common.Context);
      if (pending) {
        snapshot.hosts = pending.hosts; snapshot.scanStart = pending.start; snapshot.scanEnd = pending.end;
        snapshot.scanComplete = true; snapshot.note = '自动扫描快照';
      }
      const insertedId = await this.localStore.saveSnapshot(snapshot);
      if (!Number.isSafeInteger(insertedId) || insertedId <= 0) throw new Error('数据库未返回有效记录编号');
      if (pending && this.pendingScans[0] === pending) {
        this.pendingScans.shift();
        scanConfirmation = !this.scanActive && !this.pendingScans.length;
      }
      saved = true;
      if (automatic && this.client === client && this.accessGeneration === generation && this.networkIdentity === network &&
        this.link === '已获取地址' && this.dnsAddress === snapshot.dns) {
        this.connectionRecorded = true;
        this.recordedDns = snapshot.dns;
      }
      const rows = await this.localStore.snapshots();
      this.updateHistoryRows(rows);
      const retained = rows.some((row: NetworkSnapshot): boolean => row.id === insertedId);
      if (scanConfirmation && this.client === client && generation === this.accessGeneration &&
        !this.scanActive && !this.pendingScans.length) {
        this.scanMessage = this.scanMessage.replace(' · 接入确认后自动保存',
          retained ? ' · 已保存至历史' : ' · 未保留，请检查手机时间');
      }
      if (!retained) {
        this.storageMessage = '新记录未出现在最近 200 条历史中，请检查手机日期和时间。';
        return;
      }
      this.storageMessage = '已保存 ' + (pending ? '扫描快照' : automatic ? '接入记录' : '快照') + ' · 共 ' + this.historyRows.length + ' 条';
    } catch (err) {
      if (scanConfirmation && this.client === client && generation === this.accessGeneration &&
        !this.scanActive && !this.pendingScans.length) {
        this.scanMessage = this.scanMessage.replace(' · 接入确认后自动保存', ' · 历史保留状态待确认');
      }
      this.storageMessage = (saved ? '已写入，列表刷新失败，保留状态待确认：' : '保存失败：') + String(err);
    }
    finally { this.historyBusy = false; }
  }

  private compareHistory(recordId: number, completeScan: boolean = false): void {
    this.comparisonRecord = recordId;
    this.comparisonBaseline = -1;
    try {
      const index = this.historyRows.findIndex((record: NetworkSnapshot): boolean => record.id === recordId);
      if (index < 0) throw new Error('当前记录已移除');
      const current = this.historyRows[index];
      const earlier = completeScan ? previousCompleteScan(this.historyRows, index) : this.historyRows[index + 1];
      if (!earlier) throw new Error(completeScan ? '没有同网段、同范围的较早完整扫描' : '没有更早的记录可比较');
      this.snapshotDiff = '基准 · ' + new Date(earlier.created).toLocaleString() +
        '\n本次 · ' + new Date(current.created).toLocaleString() + '\n' + compareSnapshots(earlier, current);
      this.comparisonBaseline = earlier.id;
    } catch (err) { this.snapshotDiff = '比较失败：' + String(err); }
  }

  private async saveDevice(): Promise<void> {
    if (this.savingDevice) return;
    this.savingDevice = true;
    try {
      const ip = this.ipBytes(this.deviceIp).join('.');
      if (!/^\d{1,5}$/.test(this.devicePort) || Number(this.devicePort) < 1 || Number(this.devicePort) > 65535) throw new Error('端口须为 1–65535');
      const value: DeviceRecord = { id: this.editingDeviceId, ip: ip, port: Number(this.devicePort), name: this.deviceName, note: this.deviceNote, favorite: true };
      await this.localStore.open(this.getUIContext().getHostContext() as common.Context);
      await this.localStore.saveDevice(value);
      this.deviceEditor = false;
      this.editingDeviceId = 0;
      this.storageMessage = '设备档案已保存';
      await this.loadDevices();
    } catch (err) { this.storageMessage = '保存设备失败：' + String(err); }
    finally { this.savingDevice = false; }
  }

  private async toggleFavorite(device: DeviceRecord): Promise<void> {
    try {
      await this.localStore.setFavorite(device.id, !device.favorite); await this.loadDevices();
    } catch (err) { this.storageMessage = '修改收藏失败：' + String(err); }
  }

  private selectDevice(device: DeviceRecord): void {
    this.deviceIp = device.ip; this.devicePort = device.port.toString(); this.deviceName = device.name; this.deviceNote = device.note;
    if (!this.foregroundBusy()) {
      this.portTarget = device.ip; this.portInput = device.port.toString(); this.pingTarget = device.ip; this.terminalTarget = device.ip; this.terminalPort = device.port.toString(); this.httpTarget = device.ip; this.httpPort = device.port.toString();
      this.storageMessage = '已选用档案'; this.selectedPage = 3; this.selectedTool = 1; this.showToolMenu = false;
    }
  }

  private useDeviceForRtsp(device: DeviceRecord): void {
    if (this.rtspOpening) return;
    const streamHost = /^rtsp:\/\/([^:/?#]+)(?=[:/?#]|$)/i.exec(this.rtspInput.trim())?.[1];
    const presetHost = this.rtspHost.trim().split(':')[0];
    if (presetHost !== device.ip || (this.rtspInput.trim() && streamHost !== device.ip)) {
      this.rtspHost = device.ip;
      this.rtspHikvisionChannel = '1';
      this.rtspTpChannel = '';
      this.rtspInput = '';
      this.rtspMessage = '';
    }
    this.selectedPage = 3;
    this.selectedTool = 10;
    this.showToolMenu = false;
  }

  private async recheckDevice(device: DeviceRecord): Promise<void> {
    if (!this.client || !this.bluetoothConnected || this.foregroundBusy() ||
      ((this.hotspotOn || this.hotspotBusy) && !this.queuedHealthSupported)) return;
    if (this.reading) {
      this.storageMessage = '正在读取蓝牙数据，请稍后复查';
      return;
    }
    this.managementIp = device.ip;
    this.managementPorts = device.port.toString();
    this.managementFull = false;
    this.selectedPage = 3;
    this.selectedTool = 11;
    this.showToolMenu = false;
    await this.beginManagement(device.id);
  }

  private useProbeSubnet(): void {
    const age = Date.now() - this.lastRead;
    if (!this.bluetoothConnected || this.leaseReadPending || this.link !== '已获取地址' ||
      !this.lastRead || age < 0 || age > 15000) {
      this.calculatorResult = '请先连接探针并刷新总览，获取当前 IP 和掩码。';
      return;
    }
    try {
      subnetInfo(this.ip, this.subnetMask);
    } catch (err) {
      this.calculatorResult = '探针的 IP 或掩码无效，请刷新总览。';
      return;
    }
    this.calculatorIp = this.ip;
    this.calculatorMask = this.subnetMask;
    this.calculateSubnet();
  }

  private calculateSubnet(): void {
    try {
      const input = this.calculatorIp.trim();
      if (!input) { this.useProbeSubnet(); return; }
      const separator = input.indexOf('/');
      const ip = separator < 0 ? input : input.slice(0, separator);
      let mask = separator < 0 ? this.calculatorMask.trim() : input.slice(separator);
      const prefixInput = mask;
      if (mask.startsWith('/')) {
        if (!/^\/(?:[0-9]|[12][0-9]|3[0-2])$/.test(mask)) throw new Error('前缀长度请输入 /0–/32');
        const prefix = Number(mask.slice(1));
        mask = ipv4Text(0x100000000 - Math.pow(2, 32 - prefix));
      }
      const value = subnetInfo(ip, mask);
      if (separator >= 0) {
        this.calculatorIp = ip;
        this.calculatorMask = prefixInput;
      }
      const broadcast = value.prefix >= 31 ? '无' : value.broadcast;
      const hosts = value.first === value.last ? value.first : value.first + ' – ' + value.last;
      this.calculatorResult = '网段：' + value.network + '/' + value.prefix + '\n广播地址：' + broadcast +
        '\n主机范围：' + hosts + '\n可用地址：' + value.hosts;
    } catch (err) { this.calculatorResult = String(err); }
  }

  aboutToAppear(): void {
    this.reconnectAllowed = true;
    this.initializeStore();
    this.loadOui();
  }

  private async loadOui(): Promise<void> {
    try {
      const context = this.getUIContext().getHostContext() as common.UIAbilityContext;
      const data = await context.resourceManager.getRawFileContent('oui.tsv');
      const text: string = util.TextDecoder.create('utf-8').decodeWithStream(data);
      const table = parseMacPrefixes(text);
      if (!table.size) throw new Error('厂商前缀表为空');
      this.ouiVendors = table;
      this.ouiVersion = 'MAC 厂商离线表：' + table.size + ' 条（24 / 28 / 36 位前缀）';
    } catch (err) { this.ouiVersion = 'OUI 数据未加载，厂商未知'; }
  }

  private async rememberProbe(deviceId: string): Promise<void> {
    this.lastProbeId = deviceId;
    try {
      await this.localStore.open(this.getUIContext().getHostContext() as common.Context);
      if (this.lastProbeId === deviceId) await this.localStore.saveLastProbe(deviceId);
    } catch (err) {
      if (this.lastProbeId === deviceId) this.lastProbeId = '';
    }
  }

  private async initializeStore(): Promise<void> {
    try {
      const context = this.getUIContext().getHostContext() as common.Context;
      await this.localStore.open(context);
      this.updateHistoryRows(await this.localStore.snapshots());
      const remembered = await this.localStore.lastProbe();
      if (!this.lastProbeId) this.lastProbeId = remembered;
      this.storageMessage = '本地记录已就绪 · 已存 ' + this.historyRows.length + ' 条快照';
      await this.loadDevices();
    } catch (err) { this.storageMessage = '本地数据库初始化失败：' + String(err); }
  }

  aboutToDisappear(): void {
    this.clearJobEvents();
    this.endInterfaceBatch();
    if (this.managementActive) this.managementMessage = '页面已退出，任务最终状态未确认';
    this.endManagement();
    this.endMtu();
    this.endTrace();
    this.endDhcp();
    this.reconnectAllowed = false; this.cancelReconnect();
    this.endArpPolling();
    this.endPortPolling();
    this.endPingPolling();
    this.endTerminalPolling();
    this.endHttpPolling();
    this.endNetworkToolPolling();
    this.endConfigPolling();
    this.endSnmpPolling();
    this.endSsdpPolling();
    this.endMdnsPolling();
    this.endBatchPolling();
    this.stopRefresh();
    this.stopScan();
    this.closeCurrentClient();
  }


  @Builder
  private HotspotSection() {
    Column({ space: 14 }) {
      Text('热点网关').fontSize(20).fontWeight(FontWeight.Bold).fontColor('#132B40')
      Text(this.hotspotMessage).fontSize(14)
      Row({ space: 12 }) {
        Button('开启热点').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.setHotspot(true)).enabled(this.bluetoothConnected && !this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
        Button('关闭热点').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.setHotspot(false)).enabled(this.bluetoothConnected && this.hotspotOn && !this.hotspotBusy)
      }
      if (this.hotspotSsid) {
        Text('SSID：' + this.hotspotSsid).fontSize(12).fontColor('#526977')
      }
      if (this.hotspotConfigurable && !this.hotspotOn && !this.hotspotBusy) {
        TextInput({ placeholder: this.hotspotSsid || '热点名称', text: this.hotspotNameInput })
          .onChange(value => this.hotspotNameInput = value)
        TextInput({ placeholder: '新热点密码', text: this.hotspotPasswordInput }).type(InputType.Password)
          .onChange(value => this.hotspotPasswordInput = value)
        Button('保存热点设置').onClick(() => this.saveHotspotSettings()).enabled(!this.foregroundBusy())
      }
      if (this.hotspotConfigMessage) { Text(this.hotspotConfigMessage).fontSize(12).fontColor('#526977') }
      if (this.systemControl) {
        Row({ space: 12 }) {
          Button('重启探针').onClick(() => this.confirmSystemAction(false))
          Button('恢复出厂配置').onClick(() => this.confirmSystemAction(true))
        }.enabled(!this.systemBusy && !this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      }
      if (this.systemMessage) { Text(this.systemMessage).fontSize(12).fontColor('#526977') }
      if (this.hotspotIp) {
        Text('热点网关：' + this.hotspotIp).fontSize(12).fontColor('#526977')
      }
      Text('请在手机 Wi-Fi 设置中连接。无客户端时，热点会在 10 分钟后关闭。热点开启时可提交 Ping，关闭热点后开始执行。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private ArpSection() {
    Column({ space: 14 }) {
      Text('ARP 局域网扫描').fontSize(20).fontWeight(FontWeight.Bold).fontColor('#132B40')
      Text('起始地址').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '起始 IP', text: this.scanStart }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.scanStart = v).enabled(!this.foregroundBusy() && ((!this.hotspotOn && !this.hotspotBusy) || this.queuedArpSupported))
      Text('结束地址').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '结束 IP', text: this.scanEnd }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.scanEnd = v).enabled(!this.foregroundBusy() && ((!this.hotspotOn && !this.hotspotBusy) || this.queuedArpSupported))
      Row({ space: 12 }) {
        Button(this.hotspotOn && this.queuedArpSupported ? '加入扫描队列' : '开始扫描').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginArp()).enabled(!this.foregroundBusy() && ((!this.hotspotOn && !this.hotspotBusy) || this.queuedArpSupported))
        Button('停止扫描').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.stopArp()).enabled(this.scanActive)
      }
      Button('填入默认范围').height(34).fontSize(12).backgroundColor('#EAF0FC').fontColor('#2463EB')
        .onClick(() => {
          this.scanStart = this.automaticScanRange[0]; this.scanEnd = this.automaticScanRange[1];
        }).enabled(this.bluetoothConnected && this.link === '已获取地址' && !!this.automaticScanRange[0] &&
          !this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      Text(this.scanMessage).fontSize(14)
      ForEach(this.scanRows, (row: ScanRow) => { Column({ space: 5 }) { Row() { Text(row.ip).fontSize(17).fontFamily('monospace').fontWeight(FontWeight.Medium).fontColor('#172B45'); Blank(); Text('使用 ›').fontSize(12).fontColor('#2463EB') }.width('100%'); Text(row.mac).fontSize(12).fontFamily('monospace').fontColor('#74849B'); Text(macIdentity(row.mac, this.ouiVendors)).fontSize(12).fontColor('#526977') }.alignItems(HorizontalAlign.Start).width('100%').padding({ top: 12, bottom: 12 }).border({ width: { bottom: 1 }, color: '#EDF1F7' }).onClick(() => { if (!this.foregroundBusy()) { this.portTarget = row.ip; this.pingTarget = row.ip; this.terminalTarget = row.ip; this.httpTarget = row.ip; this.deviceIp = row.ip; this.networkToolIp = row.ip; this.updateSnmpTarget(row.ip); this.updateBridgeMac(row.mac); } }) }, (row: ScanRow) => row.ip)
      Text(this.ouiVersion).fontSize(12).fontColor('#526977')
      Text('仅扫描当前网段，最多 1024 个地址。无应答不代表设备一定离线。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private PingSection() {
    Column({ space: 14 }) {
      Text('指定目标 Ping').fontSize(20).fontWeight(FontWeight.Bold).fontColor('#132B40')
      Text('目标 IPv4').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '目标 IPv4', text: this.pingTarget }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.pingTarget = v).enabled(!this.foregroundBusy())
      Text('发送次数').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '次数 1–100', text: this.pingCount }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.pingCount = v).enabled(!this.foregroundBusy())
      Row({ space: 12 }) {
        Button(this.hotspotOn || this.hotspotBusy ? '加入 Ping 队列' : '开始 Ping').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginPing()).enabled(!this.foregroundBusy() && this.bluetoothConnected)
        Button('停止 Ping').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.stopPing()).enabled(this.pingActive)
      }
      Text(this.pingMessage).fontSize(14)
      Text(this.pingStats).fontSize(14)
      Text('延迟精度为 1 ms，<1 ms 不代表零延迟。\n间隔 1 秒，单包超时 1 秒；停止后仅统计已完成的探测包。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private TerminalSection() {
    Column({ space: 14 }) {
      Text('SSH / Telnet 终端').fontSize(20).fontWeight(FontWeight.Bold).fontColor('#132B40')
      Row({ space: 12 }) {
        Button('SSH').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => { this.terminalSsh = true; this.terminalPort = '22'; }).enabled(!this.foregroundBusy())
        Button('Telnet').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => { this.terminalSsh = false; this.terminalPort = '23'; }).enabled(!this.foregroundBusy())
      }
      Text(this.terminalSsh ? '当前：SSH' : '当前：Telnet').fontSize(14)
      Text('目标 IPv4').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '目标 IPv4', text: this.terminalTarget }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.terminalTarget = v).enabled(!this.foregroundBusy())
      Text('端口').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '端口（SSH 通常 22，Telnet 通常 23）', text: this.terminalPort }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.terminalPort = v).enabled(!this.foregroundBusy())
      Row({ space: 12 }) {
        Button('连接终端').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginTerminal()).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
        Button('断开').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.closeTerminal()).enabled(this.terminalActive)
      }
      Text(this.terminalMessage).fontSize(14)
      if (this.terminalSsh && this.sshFingerprint) {
        Text('主机 SHA-256 指纹（十六进制）：\n' + this.sshFingerprint).fontSize(12).fontFamily('monospace')
      }
      if (this.terminalSsh && this.sshAwaitingApproval) {
        Text('请与设备管理员提供的主机指纹核对；确认后才发送登录信息。').fontSize(12)
        Text('SSH 用户名').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
        TextInput({ placeholder: 'SSH 用户名', text: this.sshUser }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.sshUser = v)
        Text('SSH 密码').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
        TextInput({ placeholder: 'SSH 密码', text: this.sshPassword }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').type(InputType.Password).onChange(v => this.sshPassword = v)
        Row({ space: 8 }) {
          Button('保存凭据').height(34).fontSize(12).onClick(() => this.manageCredential(true, 'save'))
          Button('填入凭据').height(34).fontSize(12).onClick(() => this.manageCredential(true, 'read'))
          Button('删除凭据').height(34).fontSize(12).onClick(() => this.manageCredential(true, 'remove'))
        }.enabled(!this.credentialBusy)
        if (this.sshVaultMessage) { Text(this.sshVaultMessage).fontSize(12).fontColor('#526977') }
        Button('指纹一致，登录').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.approveSsh())
      }
      Scroll() { Text(this.terminalOutput || '等待设备回显…').fontSize(13).fontFamily('monospace').width('100%') }.height(220).width('100%').align(Alignment.TopStart)
      Text('命令/登录输入').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '命令/登录输入，发送时自动回车', text: this.terminalInput }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').type(this.terminalHidden ? InputType.Password : InputType.Normal).onChange(v => this.terminalInput = v).enabled(this.terminalConnected)
      Row({ space: 12 }) {
        Text('隐藏输入').fontSize(14)
        Toggle({ type: ToggleType.Switch, isOn: this.terminalHidden }).onChange(v => this.terminalHidden = v)
        Button('发送').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.sendTerminal()).enabled(this.terminalConnected)
      }
      Text('SSH 使用加密连接，Telnet 为明文连接。蓝牙直接连接，无需配对码。首版为英文行终端，输入不保存；无收发 10 分钟断开。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private HttpSection() {
    Column({ space: 14 }) {
      Text('HTTP / HTTPS 探测').fontSize(20).fontWeight(FontWeight.Bold).fontColor('#132B40')
      Text('目标 IPv4').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '目标 IPv4', text: this.httpTarget }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.httpTarget = v).enabled(!this.foregroundBusy())
      Text('端口').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '端口', text: this.httpPort }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.httpPort = v).enabled(!this.foregroundBusy())
      Text('路径').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '路径，例如 /', text: this.httpPath }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.httpPath = v).enabled(!this.foregroundBusy())
      Row({ space: 12 }) {
        Text('HTTPS').fontSize(14)
        Toggle({ type: ToggleType.Switch, isOn: this.httpTls }).onChange(v => { this.httpTls = v; this.httpPort = v ? '443' : '80'; }).enabled(!this.foregroundBusy())
      }
      Row({ space: 12 }) {
        Button('探测网页').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginHttp()).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
        Button('停止探测').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.stopHttp()).enabled(this.httpActive)
      }
      Text(this.httpMessage).fontSize(14)
      Text(this.httpResult).fontSize(14)
      Text('只读取页面前 4KB，不自动跟随重定向；HTTPS 保留证书校验。标题和 Server 仅作识别线索。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private NetworkSection() {
    Column({ space: 14 }) {
      Text('主机名 / 唤醒 / 时间查询').fontSize(20).fontWeight(FontWeight.Bold).fontColor('#132B40')
      Text('反查目标 / NTP 服务器 IPv4').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '反查目标 / NTP 服务器 IPv4', text: this.networkToolIp }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.networkToolIp = v).enabled(!this.foregroundBusy())
      Row({ space: 12 }) {
        Button('DNS 反查').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginNetworkTool(1)).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
        Button('NTP 查询').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginNetworkTool(3)).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      }
      Button('NetBIOS 名称查询').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginNetworkTool(4)).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      Text('唤醒目标 MAC').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '唤醒目标 MAC', text: this.wolMac }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.updateBridgeMac(v)).enabled(!this.foregroundBusy())
      Row({ space: 12 }) {
        Button('发送唤醒包').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginNetworkTool(2)).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
        Button('取消').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.stopNetworkTool()).enabled(this.networkToolActive)
      }
      Text(this.networkToolMessage).fontSize(14)
      if (this.networkToolSourceLabel()) {
        Text(this.networkToolSourceLabel()).fontSize(12).fontColor('#526977')
      }
      Text(this.networkToolResult).fontSize(14)
      Text('DNS 反查使用当前配置的 DNS；NetBIOS 查询指定目标 UDP 137，需目标启用该服务，未响应不等于离线。NTP 需填写提供时间服务的服务器。唤醒需要目标设备支持并已启用 WOL。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private ConfigSection() {
    Column({ space: 14 }) {
      Text('静态 IP / DHCP').fontSize(20).fontWeight(FontWeight.Bold).fontColor('#132B40')
      Text('探针状态 · ' + this.addressSummary).fontSize(14).fontWeight(FontWeight.Medium).fontColor('#2463EB')
      Text('下方为静态配置草稿。恢复 DHCP 无需清空这些输入。').fontSize(12).lineHeight(18).fontColor('#526977')
      Text('静态 IP').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '静态 IP', text: this.staticIp }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.staticIp = v).enabled(!this.foregroundBusy())
      Text('掩码').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '掩码', text: this.staticMask }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.staticMask = v).enabled(!this.foregroundBusy())
      Text('网关').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '网关，可留空', text: this.staticGateway }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.staticGateway = v).enabled(!this.foregroundBusy())
      Text('DNS').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: 'DNS，可留空', text: this.staticDns }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.staticDns = v).enabled(!this.foregroundBusy())
      Row({ space: 12 }) {
        Button('应用静态 IP').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.confirmNetwork(false)).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
        Button('恢复 DHCP').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.confirmNetwork(true)).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      }
      Button('取消地址预检查').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.cancelConfig()).enabled(this.configActive && this.configChecking)
      Text(this.configMessage).fontSize(14)
      Text('参数会保存到板子，重启后仍生效。地址切换通过蓝牙操作；无需手机加入热点。无需蓝牙配对码。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private SnmpSection() {
    Column({ space: 14 }) {
      Text('SNMP GET / WALK').fontSize(20).fontWeight(FontWeight.Bold).fontColor('#132B40')
      Text('SNMP 设备 IPv4').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: 'SNMP 设备 IPv4', text: this.snmpTarget }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.updateSnmpTarget(v)).enabled(!this.foregroundBusy())
      Text('只读团体字').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '只读团体字', text: this.snmpCommunity }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').type(InputType.Password).onChange(v => this.snmpCommunity = v).maxLength(64).enabled(!this.foregroundBusy())
      Row({ space: 8 }) {
        Button('保存凭据').height(34).fontSize(12).onClick(() => this.manageCredential(false, 'save'))
        Button('填入凭据').height(34).fontSize(12).onClick(() => this.manageCredential(false, 'read'))
        Button('删除凭据').height(34).fontSize(12).onClick(() => this.manageCredential(false, 'remove'))
      }.enabled(!this.credentialBusy && !this.foregroundBusy())
      if (this.snmpVaultMessage) { Text(this.snmpVaultMessage).fontSize(12).fontColor('#526977') }
      Text('OID').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: 'OID，GET 多个以逗号分隔；WALK 单个根', text: this.snmpOids }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.snmpOids = v).enabled(!this.foregroundBusy())
      Row({ space: 12 }) {
        Button('系统描述/名称').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.snmpOids = '1.3.6.1.2.1.1.1.0,1.3.6.1.2.1.1.5.0').enabled(!this.foregroundBusy())
        Button('接口表根').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.snmpOids = '1.3.6.1.2.1.2.2').enabled(!this.foregroundBusy())
      }
      Row({ space: 12 }) {
        Button('GET').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginSnmp(false)).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
        Button('WALK').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginSnmp(true)).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
        Button('停止').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.stopSnmp()).enabled(this.snmpActive)
      }
      Text('MAC 定位（BRIDGE-MIB）').fontSize(18).fontWeight(FontWeight.Bold)
      Text('待定位 MAC').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '待定位 MAC（交换机地址填上方 SNMP 设备 IP）', text: this.wolMac }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.updateBridgeMac(v)).enabled(!this.foregroundBusy())
      Button('查询 MAC 的桥端口及状态').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.queryBridge(false)).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      Text('上一步返回的桥端口').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '上一步返回的桥端口', text: this.bridgePort }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.updateBridgePort(v)).enabled(!this.foregroundBusy())
      Button('查询桥端口对应 ifIndex').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.queryBridge(true)).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      Text('分两次只读查询，每次需输入团体字。FDB 状态 3=已学习，2=无效；端口 0=未学习。返回的 ifIndex 可填入下方接口查询。跨 VLAN 表需设备支持 Q-BRIDGE-MIB，共享 FDB 会列出关联 VLAN；结果可能是上联口，不能证明终端直接连接。').fontSize(12).fontColor('#526977')
      Button('读取桥端口与 MAC 表').height(42).fontSize(14)
        .onClick(() => this.beginInterfaceBatch(true)).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      Button('读取跨 VLAN 的 MAC 表').height(42).fontSize(14)
        .onClick(() => this.beginInterfaceBatch(true, true)).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      ForEach(this.vlanBridgeRows, (row: VlanBridgeRow) => {
        Column({ space: 4 }) {
          Text(row.bridge.mac + ' · FDB ' + row.fdb).fontSize(14)
          Text('VLAN ' + (row.vlan || '未读取') + ' · 桥端口 ' + row.bridge.port + ' · ifIndex ' + (row.bridge.index || '未读取')).fontSize(13)
          if (row.bridge.status) { Text(row.bridge.status).fontSize(12).fontColor('#526977') }
        }.alignItems(HorizontalAlign.Start)
      }, (row: VlanBridgeRow) => row.key)
      ForEach(this.bridgeRows, (row: BridgeRow) => {
        Column({ space: 4 }) {
          Text(row.mac).fontSize(14)
          Text('桥端口 ' + row.port + ' · ifIndex ' + (row.index || '未读取')).fontSize(13)
          if (row.status) { Text(row.status).fontSize(12).fontColor('#526977') }
        }.alignItems(HorizontalAlign.Start)
      }, (row: BridgeRow) => row.mac)
      Text('按指标遍历接口').fontSize(15).fontWeight(FontWeight.Medium).fontColor('#172B45')
      Select([{ value: '运行状态' }, { value: '接口名称' }, { value: '接口速率' }, { value: '接收错误' }, { value: '发送错误' }])
        .selected(this.interfaceWalkMetric).onSelect((index: number) => this.interfaceWalkMetric = index).enabled(!this.foregroundBusy())
      Button('读取全部五项接口指标').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF')
        .onClick(() => this.beginInterfaceBatch()).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      Button('遍历所选指标').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF')
        .onClick(() => this.walkInterfaces()).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      Text('每次读取一列，最多 64 条，达到上限会标明结果不完整。').fontSize(12).fontColor('#526977')
      Text('接口 ifIndex').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '接口 ifIndex（不一定等于面板端口号）', text: this.interfaceIndex }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.interfaceIndex = v).enabled(!this.foregroundBusy())
      Button('读取指定接口状态').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.queryInterface()).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      Button('读取接口状态及 64 位流量').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.queryInterface(false, true)).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      Button('读取接口状态及错误计数').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.queryInterface(true)).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      Text(this.snmpMessage).fontSize(14)
      if (this.interfaceWalkSummary) { Text(this.interfaceWalkSummary).fontSize(12).fontColor('#526977') }
      ForEach(this.interfaceRows, (row: InterfaceStatus) => {
        Column({ space: 6 }) {
          Text('接口索引 ' + row.index + ' · ' + row.name).fontSize(16).fontWeight(FontWeight.Bold)
          Text(row.description).fontSize(14)
          Text('管理：' + row.admin + ' · 运行：' + row.oper).fontSize(14)
          Text('速率：' + row.speed + '\n接收累计：' + row.received + '\n发送累计：' + row.sent).fontSize(13)
          Text('接收错误：' + row.inputErrors + '\n发送错误：' + row.outputErrors).fontSize(13)
        }.alignItems(HorizontalAlign.Start).padding(12).backgroundColor('#FFFFFF').width('100%')
      }, (row: InterfaceStatus) => row.index.toString())
      Text('接口可能是物理端口、VLAN 或逻辑接口。字段未返回时显示未读取；累计计数不是实时速率。').fontSize(12).fontColor('#526977')

      ForEach(this.snmpRows, (row: SnmpRow) => {
        Column({ space: 4 }) {
          Text(row.oid).fontSize(12).fontFamily('monospace')
          Text(this.snmpValueText(row)).fontSize(14)
          Text(bridgeValueLabel(row.oid, row.type, row.value)).fontSize(13).fontColor('#526977')
          if (bridgePortForMapping(row.oid, row.type, row.value, row.truncated)) {
            Button('填入桥端口').height(34).fontSize(12)
              .onClick(() => { if (this.canReuseSnmpResult(row.oid)) this.updateBridgePort(bridgePortForMapping(row.oid, row.type, row.value, row.truncated)); })
              .enabled(this.canReuseSnmpResult(row.oid))
          } else if (bridgeInterfaceForQuery(row.oid, row.type, row.value, row.truncated)) {
            Button('填入接口编号').height(34).fontSize(12)
              .onClick(() => { if (this.canReuseSnmpResult(row.oid)) this.interfaceIndex = bridgeInterfaceForQuery(row.oid, row.type, row.value, row.truncated); })
              .enabled(this.canReuseSnmpResult(row.oid))
          }
        }.alignItems(HorizontalAlign.Start)
      }, (row: SnmpRow) => row.oid)
      Text('仅 SNMPv2c 只读 GET/GETNEXT，不执行 SET。WALK 最多 64 条 / 30 秒。团体字仅在当前任务使用，SNMPv2c 通信不加密。无需蓝牙配对码。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private RtspSection() {
    Column({ space: 12 }) {
      Text('摄像头 RTSP 预览').fontSize(20).fontWeight(FontWeight.Bold)
      Text('rtsp://摄像机IPv4:554/流路径').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '摄像头 IP 或主机名，可附端口', text: this.rtspHost })
        .height(42).fontSize(14).maxLength(260).onChange(v => this.rtspHost = v)
      Row({ space: 8 }) {
        Text('海康通道').fontSize(13)
        TextInput({ text: this.rtspHikvisionChannel, placeholder: '1' }).type(InputType.Number)
          .height(36).width(84).fontSize(14).maxLength(3).onChange(value => this.rtspHikvisionChannel = value)
      }
      Row({ space: 8 }) {
        Button('海康主码流').layoutWeight(1).fontSize(12).onClick(() => this.fillRtspPreset(true, false))
        Button('海康子码流').layoutWeight(1).fontSize(12).onClick(() => this.fillRtspPreset(true, true))
      }.width('100%')
      TextInput({ text: this.rtspTpChannel, placeholder: 'TP-LINK 双目镜头 1 或 2，单目留空' })
        .type(InputType.Number).height(36).fontSize(14).maxLength(1).onChange(value => this.rtspTpChannel = value)
      Row({ space: 8 }) {
        Button('TP-LINK 主码流').layoutWeight(1).fontSize(12).onClick(() => this.fillRtspPreset(false, false))
        Button('TP-LINK 子码流').layoutWeight(1).fontSize(12).onClick(() => this.fillRtspPreset(false, true))
      }.width('100%')
      TextInput({ placeholder: 'rtsp://摄像机IPv4:554/流路径', text: this.rtspInput }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.rtspInput = v).maxLength(2048)
      Button('用手机播放器打开').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.openRtsp()).enabled(!this.foregroundBusy() && !this.rtspOpening)
      Button('复制流地址').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB')
        .onClick(() => this.copyRtsp()).enabled(!this.rtspOpening && this.rtspInput.trim().length > 0)
      Text(this.rtspMessage).fontSize(14)
      Text('先在连接页开启探针热点，再让手机连接热点。实际解码、认证和播放由手机播放器完成；当前应用不内置RTSP解码。流路径请按摄像机说明填写，账号密码在播放器中输入。地址不保存到档案或报告。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private MtuSection() {
    Column({ space: 12 }) {
      Text('IPv4 路径 MTU 探测').fontSize(20).fontWeight(FontWeight.Bold)
      Text('目标 IPv4').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '目标 IPv4（需响应 ICMP）', text: this.mtuTarget }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.mtuTarget = v).enabled(!this.foregroundBusy())
      Button(this.hotspotOn && this.queuedMtuSupported ? '加入 MTU 队列' : '开始 DF 测量').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginMtu()).enabled(this.bluetoothConnected && !this.foregroundBusy() && (!this.hotspotOn || this.queuedMtuSupported))
      Button('停止').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.stopMtu()).enabled(this.mtuActive)
      Text(this.mtuMessage).fontSize(14)
      if (this.mtuOrigin) {
        Text(this.accessLabel(this.mtuGeneration) + ' · ' + this.mtuOrigin).fontSize(12).fontColor('#526977')
      }
      Text(this.mtuSummary).fontSize(14)
      Text('大小包含IPv4头和ICMP头。最多1500字节、约30秒；超时可能来自过滤、丢包或不支持回应，不能作为MTU上限。结果只代表本次目标和路径。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private TraceSection() {
    Column({ space: 12 }) {
      Text('Traceroute').fontSize(20).fontWeight(FontWeight.Bold)
      Text('目标 IPv4').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '目标 IPv4', text: this.traceTarget }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.traceTarget = v).enabled(!this.foregroundBusy())
      Text('最大跳数1–16').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '最大跳数1–16', text: this.traceHops }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.traceHops = v).enabled(!this.foregroundBusy())
      Button(this.hotspotOn && this.queuedTraceSupported ? '加入逐跳探测队列' : '开始逐跳探测').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginTrace()).enabled(this.bluetoothConnected && !this.foregroundBusy() && (this.queuedTraceSupported || (!this.hotspotOn && !this.hotspotBusy)))
      Button('停止').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.stopTrace()).enabled(this.traceActive)
      if (this.traceOrigin) {
        Text(this.accessLabel(this.traceGeneration) + ' · ' + this.traceOrigin).fontSize(12).fontColor('#526977')
      }
      Text(this.traceMessage).fontSize(14)
      ForEach(this.traceRows, (row: TracePage) => {
        Text(row.hop + ' · ' + (row.kind === 0 ? '* 未响应' : row.source + ' · ' + (row.ms === 0 ? '<1' : row.ms) + ' ms · ' + (row.kind === 1 ? '目标回应' : row.kind === 2 ? 'TTL超时' : '不可达，代码 ' + row.code))).fontSize(14)
      }, (row: TracePage) => String(row.hop))
      Text('每跳1包、等待约1秒。未知跳点可能由过滤或限速造成，不能直接判定故障；单次结果不能保证路径稳定或完整。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private DhcpSection() {
    Column({ space: 12 }) {
      Text('DHCP 服务器探测').fontSize(20).fontWeight(FontWeight.Bold)
      Button('发送一次 Discover').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginDhcp()).enabled(!this.foregroundBusy() && !this.hotspotOn)
      Button('停止收集').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.stopDhcp()).enabled(this.dhcpActive)
      Text(this.dhcpMessage).fontSize(14)
      if (this.dhcpOrigin) {
        Text(this.dhcpOrigin).fontSize(12).fontColor('#526977')
        Text(this.offerSummary()).fontSize(14).lineHeight(22).fontColor('#172B45')
        if (!this.dhcpActive && this.dhcpGeneration === this.accessGeneration) {
          TextInput({ placeholder: '交换机管理 IPv4', text: this.snoopingIp }).onChange(v => this.snoopingIp = v)
          Button('填入 TP-LINK 状态 OID').onClick(() => this.snoopingStatusOid = '1.3.6.1.4.1.11863.6.27.1.1.1.0')
          TextInput({ placeholder: 'Snooping 状态 OID', text: this.snoopingStatusOid }).onChange(v => this.snoopingStatusOid = v)
          TextInput({ placeholder: 'Snooping 丢弃计数 OID（选填）', text: this.snoopingCounterOid }).onChange(v => this.snoopingCounterOid = v)
          TextInput({ placeholder: '只读 SNMP 团体字', text: this.snmpCommunity }).type(InputType.Password).onChange(v => this.snmpCommunity = v)
          Button('从交换机读取').enabled(this.bluetoothConnected && !this.foregroundBusy()).onClick(() => this.readSnooping())
          Text(this.snmpMessage).fontSize(12)
        }
        if (this.snoopingResult) Text(this.snoopingResult).fontSize(12)
        if (!this.dhcpActive) {
          TextArea({ placeholder: '交换机、VLAN、可信端口及 Snooping 计数（选填）', text: this.dhcpSwitchNote })
            .maxLength(512).height(76).fontSize(13).borderRadius(12).backgroundColor('#F2F5FA')
            .onChange(value => this.dhcpSwitchNote = value)
        }
      }
      ForEach(this.dhcpRows, (row: DhcpPage) => {
        Column({ space: 6 }) {
          Text('服务器标识：' + row.server + '\n帧来源 MAC：' + (row.source_mac || '未提供') + '\n提议地址：' + row.offered + '\n掩码：' + row.mask + '\n网关：' + row.gateway + '\n首选 DNS：' + row.dns + '\n租期：' + row.lease_seconds + ' 秒').fontSize(14)
          if (row.source_mac) {
            Button('用此 MAC 定位端口').fontSize(12).height(34)
              .onClick(() => this.useOfferSourceForBridge(row))
              .enabled(!this.foregroundBusy() && this.bluetoothConnected && this.dhcpGeneration === this.accessGeneration)
          }
        }.alignItems(HorizontalAlign.Start)
      }, (row: DhcpPage) => (row.server || '') + '/' + (row.source_mac || ''))
      Text('只收集 Offer，不发送 Request、不应用地址。5秒窗口未发现不代表网络没有 DHCP；帧来源 MAC 可能属于中继设备；交换机是否启用 DHCP snooping 需查设备配置。0.0.0.0/租期0可能表示未提供对应参数。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private LldpSection() {
    Column({ space: 12 }) {
      Text('LLDP / CDP 邻居').fontSize(20).fontWeight(FontWeight.Bold)
      Button('监听30秒').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.controlLldp(true)).enabled(!this.foregroundBusy() && !this.hotspotOn)
      Button('停止监听').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.controlLldp(false))
      Button(this.lldpBusy ? '正在读取' : '读取邻居公告').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.readLldp()).enabled(!this.lldpBusy && (!this.foregroundBusy() || this.lldpListening))
      Text(this.lldpMessage).fontSize(14)
      if (this.lldpReadAt !== '未读取') {
        Text('快照读取时间：' + this.lldpReadAt + '\n来源网络：' + (this.lldpNetwork || '未确认'))
          .fontSize(12).fontColor('#526977')
      }
      ForEach(this.lldpRows, (row: LldpRow) => {
        Text(row.protocol + '\n来源：' + row.source + '\nChassis ID：' + row.fields[0] + '\nPort ID：' + row.fields[1] + '\n系统名：' + row.fields[2] + (row.protocol === 'CDP' ? '\n平台：' : '\n端口描述：') + row.fields[3] + '\n系统描述：' + row.fields[4] + '\n管理 IPv4：' + (row.management || '未公告或未解析') + (row.managementV6 ? '\n管理 IPv6：' + row.managementV6 : '') + '\n系统能力位图：' + row.capabilities + (row.protocol === 'LLDP' ? ' / 启用 ' + row.enabled : '（CDP格式）') + '\n读取时公告年龄：' + Math.floor(row.age / 1000) + ' 秒 · 剩余 TTL：' + Math.floor(row.remaining / 1000) + ' 秒' + (row.truncated ? '\n部分字段已截断' : '')).fontSize(14)
      }, (row: LldpRow) => row.protocol + row.source + row.fields[0] + row.fields[1])
      Text('关闭热点后监听 30 秒，再读取邻居公告。最多显示 8 个邻居，显示的是读取时的快照。监听结束后会恢复网口过滤；如读取为空，请确认交换机端口已开启 LLDP 或 CDP。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private SsdpSection() {
    Column({ space: 14 }) {
      Text('SSDP / UPnP 服务发现').fontSize(20).fontWeight(FontWeight.Bold).fontColor('#132B40')
      Row({ space: 12 }) {
        Button('发现 UPnP').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginSsdp()).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
        Button('停止发现').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.stopSsdp()).enabled(this.ssdpActive)
      }
      Text(this.ssdpMessage).fontSize(14)
      ForEach(this.ssdpRows, (row: SsdpRow) => {
        Column({ space: 4 }) {
          Text(row.ip + ' · ' + row.service).fontSize(14)
          Text('Server：' + row.server + '\nUSN：' + row.usn + '\n描述地址：' + row.location + (row.truncated ? '\n部分长字段已截断' : '')).fontSize(12)
        }.alignItems(HorizontalAlign.Start)
      }, (row: SsdpRow) => row.ip + row.usn + row.service)
      Text('约 4 秒收集回应，最多 32 条；一个设备可有多条服务。无回应不代表离线。描述地址是设备自报内容，不自动打开。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private MdnsSection() {
    Column({ space: 14 }) {
      Text('mDNS / DNS-SD 服务发现').fontSize(20).fontWeight(FontWeight.Bold).fontColor('#132B40')
      Text('服务类型').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '服务类型，留空自动枚举；例如 _http._tcp', text: this.mdnsFilter }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.mdnsFilter = v).enabled(!this.mdnsActive)
      Row({ space: 12 }) {
        Button('发现 mDNS').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginMdns()).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
        Button('停止发现').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.stopMdns()).enabled(this.mdnsActive)
      }
      Text(this.mdnsMessage).fontSize(14)
      ForEach(this.mdnsRows, (row: MdnsRow) => {
        Column({ space: 4 }) {
          Text((row.instance || row.hostname) + ' · ' + row.service).fontSize(14)
          Text('主机：' + row.hostname + '\n地址：' + row.addresses + '\n端口：' + row.port + '\nTXT：' + row.txt + (row.truncated ? '\n部分字段已截断' : '')).fontSize(12)
          Button('用作探测目标').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.useMdns(row)).enabled(!this.mdnsActive)
        }.alignItems(HorizontalAlign.Start)
      }, (row: MdnsRow) => row.instance + row.service + row.hostname)
      Text('自动枚举最多 16 类服务、保存 32 条实例；约 25 秒内结束。未回应不代表离线，网络可能限制组播。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private BatchSection() {
    Column({ space: 14 }) {
      Text('网段批量 Ping').fontSize(20).fontWeight(FontWeight.Bold).fontColor('#132B40')
      Text('起始 IPv4').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '起始 IPv4', text: this.batchStart }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.batchStart = v).enabled(!this.batchActive)
      Text('结束 IPv4').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '结束 IPv4', text: this.batchEnd }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.batchEnd = v).enabled(!this.batchActive)
      Row({ space: 12 }) {
        Button('批量 Ping').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginBatch()).enabled(!this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
        Button('停止探测').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.stopBatch()).enabled(this.batchActive)
      }
      Button('填入默认范围').height(34).fontSize(12).backgroundColor('#EAF0FC').fontColor('#2463EB')
        .onClick(() => {
          this.batchStart = this.automaticScanRange[0]; this.batchEnd = this.automaticScanRange[1];
        }).enabled(this.bluetoothConnected && this.link === '已获取地址' && !!this.automaticScanRange[0] &&
          !this.foregroundBusy() && !this.hotspotOn && !this.hotspotBusy)
      Text(this.batchMessage).fontSize(14)
      ForEach(this.batchRows, (row: BatchRow) => { Text(row.ip + ' · ' + this.pingDelay(row.ms)).fontSize(14) }, (row: BatchRow) => row.ip)
      Text('每个地址 1 次，超时 300ms；最多 1024 地址 / 60 秒。只列收到回应的地址，无回应可能是禁 Ping。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private PortsSection() {
    Column({ space: 14 }) {
      Text('TCP 端口体检').fontSize(20).fontWeight(FontWeight.Bold).fontColor('#132B40')
      Text('目标 IP').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '目标 IP', text: this.portTarget }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.portTarget = v).enabled(!this.portActive)
      Row({ space: 8 }) {
        Button('常用管理').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').fontSize(13).onClick(() => this.usePortPreset('22,23,80,443,445,3389,8080,8443')).enabled(!this.foregroundBusy())
        Button('网页管理').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').fontSize(13).onClick(() => this.usePortPreset('80,443,8080,8443')).enabled(!this.foregroundBusy())
        Button('摄像设备').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').fontSize(13).onClick(() => this.usePortPreset('80,443,554,8080')).enabled(!this.foregroundBusy())
      }
      Text('端口').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '端口，用逗号分隔', text: this.portInput }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.portInput = v).enabled(!this.portActive)
      Row({ space: 12 }) {
        Button(this.hotspotOn && this.queuedTcpSupported ? '加入端口队列' : '扫描端口').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.beginPort()).enabled(!this.foregroundBusy() && ((!this.hotspotOn && !this.hotspotBusy) || this.queuedTcpSupported))
        Button('停止').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.stopPort()).enabled(this.portActive)
      }
      Text(this.portMessage).fontSize(14)
      ForEach(this.portRows, (row: PortRow) => { Text(this.portLabel(row)).fontSize(14) }, (row: PortRow) => row.port.toString())
      Text('可点选 ARP 结果设为目标。单端口超时 300ms；开放只代表 TCP 连接成功。端口用途为常见约定，实际服务需进一步探测。').fontSize(12).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private DataLine(label: string, value: string) {
    Row() {
      Text(label).fontSize(13).fontColor('#74849B')
      Blank()
      Text(value).fontSize(14).fontColor('#172B45').fontFamily('monospace').textAlign(TextAlign.End).layoutWeight(1)
    }.width('100%').padding({ top: 9, bottom: 9 })
  }

  @Builder
  private OverviewSection() {
    Column({ space: 12 }) {
      Row() {
        Text('以太网地址').fontSize(13).fontColor('#74849B')
        Blank()
        Text(this.link).fontSize(12).fontColor(this.link === '已获取地址' ? '#087F69' : '#74849B').padding({ left: 9, right: 9, top: 5, bottom: 5 }).backgroundColor(this.link === '已获取地址' ? '#E7F6F0' : '#F2F5FA').borderRadius(8)
      }.width('100%')
      Text(this.ip).fontSize(32).fontFamily('monospace').fontWeight(FontWeight.Bold).fontColor('#172B45')
      Divider().color('#EDF1F7')
      this.DataLine('子网掩码', this.subnetMask)
      this.DataLine('默认网关', this.gateway)
      this.DataLine('DNS 服务器', this.dnsAddress)
      Text(this.netDetails).fontSize(13).lineHeight(23).fontColor('#526977')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(20).backgroundColor('#FFFFFF').borderRadius(20)
    Column({ space: 12 }) {
      Text('网口流量').fontSize(17).fontWeight(FontWeight.Bold).fontColor('#172B45')
      Text(this.trafficDetails).fontSize(13).fontFamily('monospace').lineHeight(24).fontColor('#526977')
      Text('自本次启动累计，仅统计探针自身流量。重启后清零。').fontSize(11).fontColor('#8190A4')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(20).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private HistorySection() {
    if (this.bluetoothConnected) {
      Column({ space: 8 }) {
        Row() {
          Text('探针 · 本次蓝牙连接').fontSize(15).fontWeight(FontWeight.Medium).fontColor('#172B45').layoutWeight(1)
          Button(this.boardBusy ? '读取中' : '读取记录').height(32).fontSize(12).enabled(!this.boardBusy)
            .backgroundColor('#E6EDFC').fontColor('#2463EB').onClick(() => this.readBoardHistory())
        }.width('100%')
        Text('仅保留最近 8 条地址采样，蓝牙断开后清空。').fontSize(12).fontColor('#526977')
        if (this.boardMessage) { Text(this.boardMessage).fontSize(13).fontColor('#526977') }
        ForEach(this.boardRows, (item: BoardAccess) => {
          Column({ space: 4 }) {
            Divider().color('#EDF1F7')
            Text(item.ip + ' · 开机后 ' + item.uptime + ' 秒').fontSize(14).fontColor('#172B45')
            Text('掩码 ' + item.mask + ' · 网关 ' + item.gw).fontSize(12).fontColor('#526977')
          }.width('100%').alignItems(HorizontalAlign.Start)
        }, (item: BoardAccess, index: number) => index.toString() + JSON.stringify(item))
      }.width('100%').alignItems(HorizontalAlign.Start).padding(16).backgroundColor('#FFFFFF').borderRadius(16)
    }
    Row() {
      Text('本机历史 · ' + this.historyRows.length + ' / 200 条').fontSize(13).fontColor('#74849B').layoutWeight(1)
      Button(this.snapshotEditor ? '收起' : '＋ 保存快照').height(34).fontSize(12).backgroundColor('#E6EDFC').fontColor('#2463EB').borderRadius(10)
        .onClick(() => this.snapshotEditor = !this.snapshotEditor)
    }.width('100%')
    if (this.snapshotEditor) {
      Column({ space: 12 }) {
        Text('保存当前网络').fontSize(16).fontWeight(FontWeight.Bold).fontColor('#172B45')
        Text('当前地址：' + this.ip).fontSize(12).fontColor('#74849B')
        TextInput({ placeholder: '添加现场备注（可选）', text: this.snapshotNote }).height(46).fontSize(14).borderRadius(12).backgroundColor('#F2F5FA').onChange(v => this.snapshotNote = v).maxLength(500)
        Button(this.historyBusy ? '正在保存…' : '保存快照').height(42).width('100%').fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').borderRadius(12).onClick(() => this.saveSnapshot()).enabled(!this.scanActive && !this.historyBusy)
      }.padding(18).width('100%').alignItems(HorizontalAlign.Start).backgroundColor('#FFFFFF').borderRadius(18)
    }
    if (this.historyRows.length === 0) {
      Column({ space: 10 }) {
        Image($rawfile('nav-4.svg')).width(34).height(34).opacity(0.5)
        Text('还没有接入记录').fontSize(16).fontWeight(FontWeight.Medium).fontColor('#172B45')
        Text('连接探针后保存一份快照，便于下次对比网络变化。').fontSize(12).lineHeight(20).fontColor('#74849B').textAlign(TextAlign.Center)
      }.width('100%').padding(28).backgroundColor('#FFFFFF').borderRadius(18)
    }
    if (this.historyRows.length > 0) {
      TextInput({ text: this.historyQuery, placeholder: '搜索 IP、网关、DNS 或备注' })
        .width('100%').height(42).fontSize(14).backgroundColor('#FFFFFF').borderRadius(12).maxLength(100)
        .onChange(value => { this.historyQuery = value; this.filterHistory(); })
      Row({ space: 8 }) {
        Button(this.accessHistoryOnly ? '✓ 接入' : '接入').height(32).fontSize(12)
          .backgroundColor(this.accessHistoryOnly ? '#2463EB' : '#E6EDFC')
          .fontColor(this.accessHistoryOnly ? '#FFFFFF' : '#2463EB')
          .onClick(() => { this.accessHistoryOnly = !this.accessHistoryOnly; this.completeHistoryOnly = false; this.filterHistory(); })
        Button(this.completeHistoryOnly ? '✓ 完整扫描' : '完整扫描').height(32).fontSize(12)
          .backgroundColor(this.completeHistoryOnly ? '#2463EB' : '#E6EDFC')
          .fontColor(this.completeHistoryOnly ? '#FFFFFF' : '#2463EB')
          .onClick(() => { this.accessHistoryOnly = false; this.completeHistoryOnly = !this.completeHistoryOnly; this.filterHistory(); })
        Text(this.visibleHistory.length + ' 条').fontSize(12).fontColor('#526977').layoutWeight(1)
        if (this.historyQuery || this.completeHistoryOnly || this.accessHistoryOnly) {
          Button('清除').height(32).fontSize(12).fontColor('#2463EB').backgroundColor(Color.Transparent)
            .onClick(() => { this.historyQuery = ''; this.accessHistoryOnly = false; this.completeHistoryOnly = false; this.filterHistory(); })
        }
      }.width('100%')
      if (this.accessHistoryOnly) {
        Text('仅显示新版确认的接入记录，旧记录可在全部历史中查看。').fontSize(12).fontColor('#526977')
      }
      if (!this.visibleHistory.length) {
        Text('没有符合条件的记录').fontSize(14).fontColor('#526977').padding(18)
      }
    }
    ForEach(this.visibleHistory.slice(0, this.historyLimit), (row: NetworkSnapshot, index: number) => {
      if (index === 0 || new Date(row.created).toLocaleDateString() !== new Date(this.visibleHistory[index - 1].created).toLocaleDateString()) {
        Text(new Date(row.created).toLocaleDateString()).fontSize(12).fontWeight(FontWeight.Medium).fontColor('#74849B').width('100%').margin({ top: 6 })
      }
      Column({ space: 12 }) {
        Row({ space: 12 }) {
          Column({ space: 6 }) {
            Text(row.ip).fontSize(19).fontWeight(FontWeight.Medium).fontFamily('monospace').fontColor('#172B45')
            Text(new Date(row.created).toLocaleTimeString()).fontSize(11).fontColor('#8190A4')
          }.alignItems(HorizontalAlign.Start).layoutWeight(1)
          Text(this.expandedHistory === row.id ? '收起 ⌃' : '详情 ›').fontSize(12).fontColor('#2463EB')
        }.width('100%').onClick(() => this.toggleHistory(row))
        if (row.note) { Text(row.note).fontSize(13).lineHeight(20).fontColor('#526977').maxLines(this.expandedHistory === row.id ? 20 : 2) }
        if (this.expandedHistory === row.id) {
          Divider().color('#EDF1F7')
          this.DataLine('网关', row.gateway)
          this.DataLine('掩码', row.mask)
          this.DataLine('DNS', row.dns)
          Text(this.savedHostNotice).fontSize(12).lineHeight(20).fontColor('#526977')
          if (this.savedHosts.length > 0) {
            TextInput({ text: this.savedHostQuery, placeholder: '在此快照中查找 IP 或 MAC' })
              .height(38).fontSize(13).maxLength(40).backgroundColor('#F2F5FA').borderRadius(10)
              .onChange(value => { this.savedHostQuery = value; this.savedHostLimit = 10; })
            if (this.matchingSavedHosts().length === 0) {
              Text('此快照中没有匹配的设备').fontSize(12).fontColor('#526977')
            }
            ForEach(this.matchingSavedHosts().slice(0, this.savedHostLimit), (host: HostIdentity) => {
              Column({ space: 3 }) {
                Text(host.ip).fontSize(14).fontWeight(FontWeight.Medium).fontColor('#172B45')
                Text(host.mac).fontFamily('monospace').fontSize(12).fontColor('#526977')
              }.width('100%').alignItems(HorizontalAlign.Start)
            }, (host: HostIdentity) => host.ip + '/' + host.mac)
            if (this.savedHostLimit < this.matchingSavedHosts().length) {
              Button('再显示 10 条设备记录').height(32).fontSize(12).fontColor('#2463EB').backgroundColor('#EAF0FC')
                .onClick(() => this.savedHostLimit += 10)
            }
          }
          if (row.id !== this.historyRows[this.historyRows.length - 1].id) {
            if (this.completeHistoryOnly || this.historyQuery) {
              Text('比较基准从全部历史中选取').fontSize(11).fontColor('#526977')
            }
            Button('与前一次记录比较').height(36).fontSize(12).backgroundColor('#EAF0FC').fontColor('#2463EB').borderRadius(10)
              .onClick(() => this.compareHistory(row.id))
            if (row.scanComplete) {
              Button('与上次完整扫描比较').height(36).fontSize(12).fontColor('#2463EB').borderRadius(10)
                .onClick(() => this.compareHistory(row.id, true))
            }
          } else { Text('这是最早的一条记录，暂无更早记录可比较。').fontSize(11).fontColor('#8190A4') }
          if (this.comparisonRecord === row.id && this.snapshotDiff) {
            Column({ space: 8 }) {
              Text('对比结果').fontSize(13).fontWeight(FontWeight.Bold).fontColor('#172B45')
              Text(this.snapshotDiff).fontSize(12).lineHeight(21).fontColor('#526977')
            }.width('100%').alignItems(HorizontalAlign.Start).padding(12).backgroundColor('#F2F5FA').borderRadius(12)
          }
        }
      }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(18)
    }, (row: NetworkSnapshot, index: number) => row.id.toString() + '/' + index.toString())
    if (this.historyLimit < this.visibleHistory.length) {
      Button('加载更多记录').width('100%').height(40).fontSize(13).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.historyLimit = Math.min(200, this.historyLimit + 20))
    }
    Text('仅保存在本机 · 最多保留 200 条').fontSize(11).fontColor('#8190A4').width('100%').textAlign(TextAlign.Center)
  }

  @Builder
  private DevicesSection() {
    Row({ space: 8 }) {
      Button('全部').height(32).fontSize(12).backgroundColor(this.favoritesOnly ? '#EDF1F7' : '#E6EDFC').fontColor(this.favoritesOnly ? '#74849B' : '#2463EB').onClick(() => { this.loadDevices(false, 25); })
      Button('收藏').height(32).fontSize(12).backgroundColor(this.favoritesOnly ? '#E6EDFC' : '#EDF1F7').fontColor(this.favoritesOnly ? '#2463EB' : '#74849B').onClick(() => { this.loadDevices(true, 25); })
      Blank()
      Button(this.deviceEditor ? '收起' : '＋ 设备').height(32).fontSize(12).backgroundColor('#E6EDFC').fontColor('#2463EB').enabled(!this.savingDevice).onClick(() => {
        this.deviceEditor = !this.deviceEditor;
        if (this.deviceEditor) {
          this.editingDeviceId = 0;
          this.deviceIp = ''; this.devicePort = '80'; this.deviceName = ''; this.deviceNote = '';
        }
      })
    }.width('100%')
    if (this.deviceEditor) {
      Column({ space: 12 }) {
        Text(this.editingDeviceId > 0 ? '编辑设备档案' : '新增设备档案').fontSize(16).fontWeight(FontWeight.Bold).fontColor('#172B45')
        Text('管理地址').fontSize(12).fontColor('#74849B')
        TextInput({ placeholder: '管理 IP', text: this.deviceIp }).height(44).fontSize(14).borderRadius(12).backgroundColor('#F2F5FA').enabled(!this.savingDevice).onChange(v => this.deviceIp = v)
        Text('管理端口').fontSize(12).fontColor('#74849B')
        TextInput({ placeholder: '管理端口', text: this.devicePort }).height(44).fontSize(14).borderRadius(12).backgroundColor('#F2F5FA').enabled(!this.savingDevice).onChange(v => this.devicePort = v)
        TextInput({ placeholder: '设备名称（可选）', text: this.deviceName }).height(44).fontSize(14).borderRadius(12).backgroundColor('#F2F5FA').enabled(!this.savingDevice).onChange(v => this.deviceName = v).maxLength(80)
        TextInput({ placeholder: '现场备注（可选）', text: this.deviceNote }).height(44).fontSize(14).borderRadius(12).backgroundColor('#F2F5FA').enabled(!this.savingDevice).onChange(v => this.deviceNote = v).maxLength(500)
        Button(this.savingDevice ? '正在保存…' : '保存设备').enabled(!this.savingDevice).width('100%').height(42).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').borderRadius(12).onClick(() => this.saveDevice())
        Button(this.evidenceExpanded ? '收起识别线索' : '查看当前地址的识别线索').height(34).fontSize(12).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => {
          this.evidenceExpanded = !this.evidenceExpanded;
          if (this.evidenceExpanded) this.readIdentity();
        })
        if (this.evidenceExpanded) { Text(this.identifyAccess === this.accessGeneration && this.identifyTarget === this.deviceIp &&
          this.bluetoothConnected && !this.leaseReadPending && this.link === '已获取地址' && this.lastRead > 0 &&
          Date.now() >= this.lastRead && Date.now() - this.lastRead <= 15000 &&
          this.identifyText ? this.identifyText : this.deviceEvidence()).fontSize(12).lineHeight(21).fontColor('#526977') }
      }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(18)
    }
    if (this.devicesLoading) {
      Text('正在读取设备档案…').fontSize(13).fontColor('#526977')
    } else if (this.deviceRows.length === 0) {
      Column({ space: 10 }) {
        Text(this.favoritesOnly ? '还没有收藏设备' : '还没有设备档案').fontSize(16).fontWeight(FontWeight.Medium).fontColor('#172B45')
        Text(this.favoritesOnly ? '在设备卡片上点击收藏，常用设备就会出现在这里。' : '点击右上方“＋ 设备”，保存常用设备的管理地址。').fontSize(12).lineHeight(20).fontColor('#74849B').textAlign(TextAlign.Center)
      }.width('100%').padding(24).backgroundColor('#FFFFFF').borderRadius(18)
    }
    ForEach(this.deviceRows.slice(0, this.deviceLimit), (row: DeviceRecord) => {
      Column({ space: 12 }) {
        Row({ space: 8 }) {
          Column({ space: 5 }) {
            Text(row.name || '未命名设备').fontSize(16).fontWeight(FontWeight.Medium).fontColor('#172B45')
            Text(row.ip + ':' + row.port).fontSize(13).fontFamily('monospace').fontColor('#74849B')
          }.alignItems(HorizontalAlign.Start).layoutWeight(1)
          Button(row.favorite ? '★ 已收藏' : '☆ 收藏').height(32).fontSize(12).backgroundColor(row.favorite ? '#FFF4DD' : '#F2F5FA').fontColor(row.favorite ? '#A86B13' : '#74849B').onClick(() => this.toggleFavorite(row))
        }.width('100%')
        if (row.note) { Text(row.note).fontSize(12).lineHeight(20).fontColor('#526977') }
        if (row.checkedAt && row.checkedSummary) {
          Text('上次复查 · ' + new Date(row.checkedAt).toLocaleString()).fontSize(12).fontColor('#526977')
          Text(row.checkedSummary).fontSize(13).fontColor('#172B45')
          Text('来源网络 · ' + row.checkedNetwork).fontSize(12).fontColor('#74849B')
        }
        Row({ space: 10 }) {
          Button('复查').height(34).fontSize(12).backgroundColor('#2463EB').fontColor('#FFFFFF')
            .onClick(() => this.recheckDevice(row))
            .enabled(this.bluetoothConnected && !this.foregroundBusy() && (this.queuedHealthSupported || (!this.hotspotOn && !this.hotspotBusy)))
          Button('用于检测').height(34).fontSize(12).backgroundColor('#E6EDFC').fontColor('#2463EB').onClick(() => this.selectDevice(row))
          Button('编辑').enabled(!this.savingDevice).height(34).fontSize(12).backgroundColor('#F2F5FA').fontColor('#74849B').onClick(() => {
            this.editingDeviceId = row.id;
            this.deviceIp = row.ip; this.devicePort = row.port.toString(); this.deviceName = row.name; this.deviceNote = row.note; this.deviceEditor = true; this.pageScrollers[4].scrollTo({ xOffset: 0, yOffset: 0 });
          })
        }
        Button('用于摄像头预览').height(34).fontSize(12).backgroundColor('#E6EDFC').fontColor('#2463EB')
          .onClick(() => this.useDeviceForRtsp(row)).enabled(!this.rtspOpening)
      }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(18)
    }, (row: DeviceRecord) => JSON.stringify(row))
    if (this.deviceLimit < this.deviceRows.length) {
      Button('加载更多设备').enabled(!this.devicesLoading).width('100%').height(40).fontSize(13).backgroundColor('#EAF0FC').fontColor('#2463EB')
        .onClick(() => { if (!this.devicesLoading) this.loadDevices(this.favoritesOnly, this.deviceLimit + 25); })
    }
  }

  @Builder
  private ReportSection() {
    Column({ space: 16 }) {
      Image($rawfile('nav-4.svg')).width(36).height(36)
      Text('把诊断结果带走').fontSize(21).fontWeight(FontWeight.Bold).fontColor('#172B45')
      Text('汇总当前网络信息、最近检测结果及接入记录摘要，导出为文本文件。').fontSize(13).lineHeight(22).fontColor('#526977')
      Button(this.exportBusy ? '正在导出…' : '导出诊断报告').height(46).width('100%').borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.exportReport()).enabled(!this.exportBusy)
      Button('导出全部设备档案').height(44).width('100%').borderRadius(12).fontSize(14)
        .backgroundColor('#E6EDFC').fontColor('#2463EB').onClick(() => this.exportText(true)).enabled(!this.exportBusy)
      Text('档案包含全部设备的地址、名称、收藏状态、备注和最近复查结果，不受列表筛选影响。').fontSize(12).lineHeight(19).fontColor('#526977')
      if (this.exportMessage) { Text(this.exportMessage).fontSize(12).fontColor('#526977') }
      Divider().color('#EDF1F7')
      Text('报告包含网络地址、MAC 和现场备注；不包含密码、团体字或终端输入输出。保存前请确认文件位置。').fontSize(11).lineHeight(19).fontColor('#8190A4')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(22).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private CalculatorSection() {
    Column({ space: 14 }) {
      Text('子网计算器').fontSize(20).fontWeight(FontWeight.Bold).fontColor('#132B40')
      Text('IPv4').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: 'IPv4 或 IPv4/前缀', text: this.calculatorIp }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.calculatorIp = v)
      Text('掩码').fontSize(12).fontWeight(FontWeight.Medium).fontColor('#526977').margin({ bottom: -7 })
      TextInput({ placeholder: '掩码或前缀，例如 /22', text: this.calculatorMask }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').fontColor('#172B45').placeholderColor('#8190A4').onChange(v => this.calculatorMask = v)
      Row({ space: 8 }) {
        Button('计算网段').height(42).borderRadius(12).fontSize(14).backgroundColor('#2463EB').fontColor('#FFFFFF').onClick(() => this.calculateSubnet())
        Button('使用探针网段').height(42).borderRadius(12).fontSize(14).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.useProbeSubnet())
      }
      Text(this.calculatorResult).fontSize(14)
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private CheckRow(label: string, result: string, good: boolean, elapsed: string) {
    Row({ space: 10 }) {
      Text(good ? '✓' : '·').fontSize(16).fontWeight(FontWeight.Bold).fontColor(good ? '#087F69' : '#8190A4')
        .width(28).height(28).textAlign(TextAlign.Center).backgroundColor(good ? '#E7F6F0' : '#F2F5FA').borderRadius(9)
      Text(label).fontSize(14).fontColor('#172B45').layoutWeight(1)
      Column({ space: 4 }) {
        Text(result).fontSize(12).fontColor(good ? '#087F69' : '#74849B').maxLines(3).textAlign(TextAlign.End)
        if (elapsed) { Text(elapsed).fontSize(10).fontColor('#8190A4') }
      }.alignItems(HorizontalAlign.End).constraintSize({ maxWidth: 165 })
    }.width('100%').padding({ top: 7, bottom: 7 })
  }

  @Builder
  private ManagementSection() {
    Column({ space: 14 }) {
      Text('网络体检').fontSize(20).fontWeight(FontWeight.Bold).fontColor('#172B45')
      Text('同轮检查基础网络与管理设备，每一步保留事实和耗时。').fontSize(12).lineHeight(19).fontColor('#74849B')
      Row({ space: 12 }) {
        Text('包含链路、地址、网关、DNS 和外网').fontSize(12).fontColor('#526977').layoutWeight(1)
        Toggle({ type: ToggleType.Switch, isOn: this.managementFull }).onChange(v => this.managementFull = v).enabled(!this.foregroundBusy())
      }.width('100%')
      Text(this.managementFull ? '管理 IPv4（可选）' : '管理 IPv4').fontSize(12).fontColor('#526977')
      TextInput({ placeholder: '例如 192.168.1.1', text: this.managementIp }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').onChange(v => this.managementIp = v).enabled(!this.foregroundBusy())
      Text('TCP 端口（最多 8 个，留空不检测端口）').fontSize(12).fontColor('#526977')
      TextInput({ placeholder: '80,443', text: this.managementPorts }).height(46).fontSize(15).borderRadius(12).backgroundColor('#F2F5FA').onChange(v => this.managementPorts = v).enabled(!this.foregroundBusy())
      Row({ space: 12 }) {
        Button('开始检测').height(42).fontSize(14).borderRadius(12).backgroundColor('#2463EB').onClick(() => this.beginManagement()).enabled(!this.foregroundBusy() && (this.queuedHealthSupported || (!this.hotspotOn && !this.hotspotBusy)) && this.bluetoothConnected)
        Button('停止').height(42).fontSize(14).borderRadius(12).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => this.stopManagement()).enabled(this.managementActive)
      }
      if (this.managementActive || this.managementRows.length > 0) {
        Progress({ value: this.managementRows.filter((row: ManagementPage) => row.status !== 0).length, total: this.managementTotal || 1, type: ProgressType.Linear }).width('100%').color('#2463EB').backgroundColor('#EAF0FC')
      }
      Text(this.managementMessage).fontSize(13).lineHeight(21).fontColor('#526977')
      ForEach(this.managementRows, (row: ManagementPage) => {
        Text(managementLabel(row)).fontSize(13).lineHeight(21).fontColor(row.status === 1 ? '#087F69' : '#526977').width('100%').padding({ top: 7, bottom: 7 })
      }, (row: ManagementPage) => row.index.toString())
      if (this.managementRows.length) {
        Column({ space: 8 }) {
          Text('排查提示（推测）').fontSize(12).fontWeight(FontWeight.Bold).fontColor('#172B45')
          Text(managementInference(this.managementRows)).fontSize(12).lineHeight(20).fontColor('#526977')
        }.padding(12).width('100%').alignItems(HorizontalAlign.Start).backgroundColor('#F2F5FA').borderRadius(12)
      }
      if (this.managementOrigin) { Text(this.managementOrigin).fontSize(10).lineHeight(17).fontColor('#8190A4') }
      Text('包含基础网络时，留空管理 IP 只检查基础项目；端口不会执行。超时不等于离线，跳过不等于检测成功。').fontSize(11).lineHeight(18).fontColor('#8190A4')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  @Builder
  private HealthSection() {
    Column({ space: 8 }) {
      Row() {
        Text('连通性检测').fontSize(17).fontWeight(FontWeight.Bold).fontColor('#172B45')
        Blank()
        Text('自动更新').fontSize(11).fontColor('#8190A4')
      }.width('100%')
      Button('检查管理设备 ›').height(34).fontSize(12).backgroundColor('#EAF0FC').fontColor('#2463EB').onClick(() => { this.selectedPage = 3; this.selectedTool = 11; this.showToolMenu = false; })
      this.CheckRow('默认网关', this.gatewayTest, healthResponded(this.gatewayTest), this.gatewayElapsed)
      this.CheckRow('DNS 解析', this.dnsTest, this.dnsTest === '解析成功', this.dnsElapsed)
      this.CheckRow('外网连通', this.internetTest, healthResponded(this.internetTest), this.internetElapsed)
      Divider().color('#EDF1F7')
      Text('网关 / www.baidu.com / 223.5.5.5').fontSize(11).fontColor('#8190A4')
      Text('未响应可能是目标禁用 Ping，不一定代表网络故障。').fontSize(11).lineHeight(17).fontColor('#8190A4')
    }.width('100%').alignItems(HorizontalAlign.Start).padding(18).backgroundColor('#FFFFFF').borderRadius(20)
  }

  private taskName(): string {
    return this.managementActive ? (this.managementBase ? '网络体检' : '管理目标体检') : this.scanActive ? 'ARP 扫描' : this.portActive ? '端口体检' : this.pingActive ? 'Ping' : this.terminalActive ? '终端会话' : this.httpActive ? '网页探测' : this.networkToolActive ? '网络工具' : this.configActive ? '网络配置' : this.snmpActive ? 'SNMP' : this.ssdpActive ? 'SSDP 发现' : this.mdnsActive ? 'mDNS 发现' : this.batchActive ? '批量 Ping' : this.lldpListening ? 'LLDP 监听' : this.dhcpActive ? 'DHCP 服务器探测' : this.traceActive ? 'Traceroute' : this.mtuActive ? 'MTU 测量' : '';
  }

  private async stopCurrentTask(): Promise<void> {
    if (this.managementActive) await this.stopManagement();
    else if (this.mtuActive) await this.stopMtu();
    else if (this.traceActive) await this.stopTrace();
    else if (this.dhcpActive) await this.stopDhcp();
    else if (this.lldpListening) await this.controlLldp(false);
    else if (this.scanActive) await this.stopArp();
    else if (this.portActive) await this.stopPort();
    else if (this.pingActive) await this.stopPing();
    else if (this.terminalActive) await this.closeTerminal();
    else if (this.httpActive) await this.stopHttp();
    else if (this.networkToolActive) await this.stopNetworkTool();
    else if (this.configActive) await this.cancelConfig();
    else if (this.snmpActive) await this.stopSnmp();
    else if (this.ssdpActive) await this.stopSsdp();
    else if (this.mdnsActive) await this.stopMdns();
    else if (this.batchActive) await this.stopBatch();
  }

  @Builder
  private PageTitle(title: string, description: string) {
    Column({ space: 7 }) {
      Text(title).fontSize(28).fontWeight(FontWeight.Bold).fontColor('#172B45')
      Text(description).fontSize(13).lineHeight(20).fontColor('#74849B')
    }.alignItems(HorizontalAlign.Start).width('100%').padding({ top: 6, bottom: 2 })
  }

  @Builder
  private TabLabel(label: string, page: number) {
    Column({ space: 4 }) {
      Image($rawfile('nav-' + page + '.svg')).width(22).height(22).opacity(this.selectedPage === page ? 1 : 0.4)
      Text(label).fontSize(11).fontWeight(this.selectedPage === page ? FontWeight.Bold : FontWeight.Normal)
        .fontColor(this.selectedPage === page ? '#2463EB' : '#8190A4')
    }.width('100%').padding({ top: 9, bottom: 9 }).backgroundColor('#FFFFFF')
  }

  @Builder
  private ToolMenu(scanning: boolean) {
    Flex({ wrap: FlexWrap.Wrap, justifyContent: FlexAlign.SpaceBetween }) {
      ForEach(scanning ? this.scanNames : this.toolNames, (name: string, index: number) => {
        if ((name + (scanning ? this.scanDescriptions[index] : this.toolDescriptions[index])).toLowerCase().includes((scanning ? this.scanSearch : this.toolSearch).trim().toLowerCase())) {
        Column({ space: 10 }) {
          Row() {
            Image($rawfile((scanning ? 'scan-' : 'tool-') + index + '.svg')).width(24).height(24)
            Blank()
            Text('↗').fontSize(15).fontColor('#A1ADC0')
          }.width('100%')
          Text(name).fontSize(15).fontWeight(FontWeight.Medium).fontColor('#172B45').maxLines(2)
          Text(scanning ? this.scanDescriptions[index] : this.toolDescriptions[index]).fontSize(11).fontColor('#8190A4')
        }.alignItems(HorizontalAlign.Start).width('48%').height(112).padding(16).margin({ bottom: 12 })
          .backgroundColor('#FFFFFF').borderRadius(18).onClick(() => {
            if (scanning) { this.selectedScan = index; this.showScanMenu = false; this.pageScrollers[2].scrollTo({ xOffset: 0, yOffset: 0 }); }
            else { this.selectedTool = index; this.showToolMenu = false; this.pageScrollers[3].scrollTo({ xOffset: 0, yOffset: 0 }); }
          })
      }
      }, (name: string) => name)
    }.width('100%')
  }

  @Builder
  private ConnectionCard() {
    Column({ space: 16 }) {
      Row({ space: 14 }) {
        Image($rawfile('tracelan-icon.png')).width(58).height(58).borderRadius(18)
        Column({ space: 6 }) {
          Text(this.bluetoothConnected ? '探针已连接' : this.client ? '正在连接探针' : '连接你的探针').fontSize(23).fontWeight(FontWeight.Bold).fontColor('#FFFFFF')
          Text(this.client || this.phase.includes('附近未找到') ? this.phase : '蓝牙连接 · 网口检测').fontSize(12).fontColor('#C2D1EC').maxLines(2)
        }.alignItems(HorizontalAlign.Start).layoutWeight(1)
      }.width('100%')
      Text(this.client ? this.deviceId : '为探针接通电源，保持在手机附近。').fontSize(12).fontColor('#C2D1EC')
      Button(this.scanning ? '正在寻找探针…' : this.client ? '重新查找探针' : '查找并连接').height(48).width('100%').fontSize(15).fontWeight(FontWeight.Medium)
        .borderRadius(13).backgroundColor('#FFFFFF').fontColor('#2463EB').enabled(!this.scanning).onClick(() => this.scan())
      if (this.lastProbeId && !this.client) {
        Button('连接上次的探针').height(38).width('100%').fontSize(13)
          .enabled(!this.scanning).onClick(() => this.scan(this.lastProbeId))
      }
      if (this.scanning) { Text(this.raw).fontSize(11).fontColor('#C2D1EC').maxLines(3) }
    }.width('100%').alignItems(HorizontalAlign.Start).padding(22).backgroundColor('#153465').borderRadius(24)
  }

  onBackPress(): boolean {
    if (this.selectedPage === 3 && !this.showToolMenu) { this.showToolMenu = true; this.pageScrollers[3].scrollTo({ xOffset: 0, yOffset: 0 }); return true; }
    if (this.selectedPage === 2 && !this.showScanMenu) { this.showScanMenu = true; this.pageScrollers[2].scrollTo({ xOffset: 0, yOffset: 0 }); return true; }
    if (this.selectedPage !== 0) { this.selectedPage = 0; return true; }
    return false;
  }

  build() {
    Column({ space: 0 }) {
      Row({ space: 10 }) {
        Image($rawfile('tracelan-icon.png')).width(34).height(34).borderRadius(10)
        Column({ space: 2 }) {
          Text('网迹侦探 TraceLan').fontSize(17).fontWeight(FontWeight.Bold).fontColor('#172B45')
          Text('局域网诊断工具').fontSize(10).fontColor('#8190A4')
        }.alignItems(HorizontalAlign.Start).layoutWeight(1)
        Text(this.bluetoothConnected ? '已连接' : this.client ? '连接中' : '未连接').fontSize(11).fontColor(this.bluetoothConnected ? '#087F69' : '#74849B')
          .padding({ left: 10, right: 10, top: 6, bottom: 6 }).backgroundColor(this.bluetoothConnected ? '#E7F6F0' : '#EDF1F7').borderRadius(8)
      }.padding({ left: 20, right: 20, top: 10, bottom: 12 }).backgroundColor('#F4F7FC').width('100%')
      if (this.foregroundBusy()) {
        Row({ space: 8 }) {
          LoadingProgress().width(18).height(18).color('#2463EB')
          Text(this.taskName() + '进行中').fontSize(12).fontColor('#172B45').layoutWeight(1)
          Button('停止').height(30).fontSize(12).backgroundColor('#E6EDFC').fontColor('#2463EB').onClick(() => this.stopCurrentTask()).enabled(!this.configActive || this.configChecking)
        }.padding({ left: 20, right: 20, top: 8, bottom: 8 }).width('100%').backgroundColor('#EAF0FC')
      }
      Tabs({ barPosition: BarPosition.End, index: this.selectedPage }) {
        TabContent() {
          Scroll(this.pageScrollers[0]) {
            Column({ space: 16 }) {
              this.PageTitle('连接', '连接探针后，开始探索网络。')
              this.ConnectionCard()
              Text(this.notice).fontSize(12).lineHeight(19).fontColor('#74849B')
              Text('蓝牙直接连接，无需配对码。手机不必连接同一 Wi-Fi。').fontSize(11).fontColor('#8190A4')
              this.HotspotSection()
            }.padding(20).width('100%').alignItems(HorizontalAlign.Start)
          }.height('100%').align(Alignment.Top)
        }.tabBar(this.TabLabel('连接', 0))
        TabContent() {
          Scroll(this.pageScrollers[1]) {
            Column({ space: 16 }) {
              this.PageTitle('网络总览', '读数来自探针网口，手机自身的 Wi-Fi 不影响检测。')
              Text(this.notice).fontSize(13).lineHeight(21).padding(14).width('100%').backgroundColor('#EAF0FC').borderRadius(12).fontColor(this.notice === '网络检测正常' ? '#2463EB' : '#A65A00')
              Row() {
                Text('更新于 ' + this.updated).fontSize(11).fontColor('#8190A4').layoutWeight(1)
                Button('刷新').fontSize(12).height(30).backgroundColor('#E6EDFC').fontColor('#2463EB').onClick(() => this.readStatus()).enabled(!this.foregroundBusy())
              }.width('100%')
              this.OverviewSection()
              this.HealthSection()
              Button(this.historyBusy ? '正在保存…' : '保存接入快照').onClick(() => this.saveSnapshot()).enabled(!this.scanActive && !this.historyBusy)
              Text(this.storageMessage).fontSize(12).fontColor('#526977')
            }.padding(20).width('100%').alignItems(HorizontalAlign.Start)
          }.height('100%').align(Alignment.Top)
        }.tabBar(this.TabLabel('总览', 1))
        TabContent() {
          Scroll(this.pageScrollers[2]) {
            Column({ space: 16 }) {
              this.PageTitle('扫描与发现', '选择范围扫描或服务发现；结果只代表本次观测。')
              if (this.showScanMenu) {
                TextInput({ placeholder: '搜索扫描方式', text: this.scanSearch }).height(44).fontSize(14).borderRadius(13).backgroundColor('#EAF0F8').onChange(v => this.scanSearch = v)
                this.ToolMenu(true)
                if (!(this.scanNames.some((name: string, index: number) => (name + this.scanDescriptions[index]).toLowerCase().includes(this.scanSearch.trim().toLowerCase())))) { Text('没有匹配的扫描方式，试试其他关键词。').fontSize(13).fontColor('#74849B') }
              }
              else {
              Button('‹  全部发现方式').fontSize(13).height(34).backgroundColor('#E6EDFC').fontColor('#2463EB').onClick(() => this.showScanMenu = true)
              if (this.selectedScan === 0) { this.ArpSection() }
              else if (this.selectedScan === 1) { this.BatchSection() }
              else if (this.selectedScan === 2) { this.SsdpSection() }
              else if (this.selectedScan === 3) { this.MdnsSection() }
              else if (this.selectedScan === 4) { this.LldpSection() }
              else { this.DhcpSection() }
              }
            }.padding(20).width('100%').alignItems(HorizontalAlign.Start)
          }.height('100%').align(Alignment.Top)
        }.tabBar(this.TabLabel('扫描', 2))
        TabContent() {
          Scroll(this.pageScrollers[3]) {
            Column({ space: 16 }) {
              this.PageTitle('网络工具', '指定目标执行检测；改变网络配置前会再次确认。')
              if (this.showToolMenu) {
                TextInput({ placeholder: '搜索工具，如 Ping、端口、地址', text: this.toolSearch }).height(44).fontSize(14).borderRadius(13).backgroundColor('#EAF0F8').onChange(v => this.toolSearch = v)
                this.ToolMenu(false)
                if (!(this.toolNames.some((name: string, index: number) => (name + this.toolDescriptions[index]).toLowerCase().includes(this.toolSearch.trim().toLowerCase())))) { Text('没有匹配的工具，试试其他关键词。').fontSize(13).fontColor('#74849B') }
              }
              else {
              Button('‹  全部工具').fontSize(13).height(34).backgroundColor('#E6EDFC').fontColor('#2463EB').onClick(() => this.showToolMenu = true)
              if (this.selectedTool === 0) { this.PingSection() }
              else if (this.selectedTool === 1) { this.PortsSection() }
              else if (this.selectedTool === 2) { this.TerminalSection() }
              else if (this.selectedTool === 3) { this.HttpSection() }
              else if (this.selectedTool === 4) { this.SnmpSection() }
              else if (this.selectedTool === 5) { this.NetworkSection() }
              else if (this.selectedTool === 6) { this.ConfigSection() }
              else if (this.selectedTool === 7) { this.CalculatorSection() }
              else if (this.selectedTool === 8) { this.TraceSection() }
              else if (this.selectedTool === 9) { this.MtuSection() }
              else if (this.selectedTool === 10) { this.RtspSection() }
              else { this.ManagementSection() }
              }
            }.padding(20).width('100%').alignItems(HorizontalAlign.Start)
          }.height('100%').align(Alignment.Top)
        }.tabBar(this.TabLabel('工具', 3))
        TabContent() {
          Scroll(this.pageScrollers[4]) {
            Column({ space: 16 }) {
              this.PageTitle('记录', '留住网络现场，也留住排障线索。')
              Row({ space: 4 }) {
                ForEach(['接入记录', '设备档案', '诊断报告'], (name: string, index: number) => {
                  Text(name).fontSize(13).fontWeight(this.historyPane === index ? FontWeight.Bold : FontWeight.Normal)
                    .fontColor(this.historyPane === index ? '#2463EB' : '#74849B').textAlign(TextAlign.Center).layoutWeight(1).padding({ top: 11, bottom: 11 })
                    .backgroundColor(this.historyPane === index ? '#FFFFFF' : Color.Transparent).borderRadius(10)
                    .onClick(() => { this.historyPane = index; this.pageScrollers[4].scrollTo({ xOffset: 0, yOffset: 0 }); })
                }, (name: string) => name)
              }.padding(4).width('100%').backgroundColor('#E8EEF7').borderRadius(14)
              if (this.historyPane === 0) { this.HistorySection() }
              else if (this.historyPane === 1) { this.DevicesSection() }
              else { this.ReportSection() }
              Text(this.storageMessage).fontSize(11).fontColor('#8190A4')
            }.padding(20).width('100%').alignItems(HorizontalAlign.Start)
          }.height('100%').align(Alignment.Top)
        }.tabBar(this.TabLabel('历史', 4))
      }.barHeight(62).barMode(BarMode.Fixed).scrollable(false).animationDuration(0).onChange((index: number) => { this.selectedPage = index; this.pageScrollers[index].scrollTo({ xOffset: 0, yOffset: 0 }); })
        .layoutWeight(1).width('100%').backgroundColor('#F4F7FC')
    }.width('100%').height('100%').backgroundColor('#F4F7FC')
  }
}
