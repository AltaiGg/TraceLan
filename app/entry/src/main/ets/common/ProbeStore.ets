import { relationalStore } from '@kit.ArkData';
import { common } from '@kit.AbilityKit';

export interface NetworkSnapshot {
  id: number;
  created: number;
  ip: string;
  mask: string;
  gateway: string;
  dns: string;
  hosts: string;
  note: string;
  scanStart: string;
  scanEnd: string;
  scanComplete: boolean;
  accessRecord?: boolean;
}

export interface DeviceRecord {
  id: number;
  ip: string;
  port: number;
  name: string;
  note: string;
  favorite: boolean;
  checkedAt?: number;
  checkedNetwork?: string;
  checkedSummary?: string;
}

export interface DeviceCheck {
  deviceId: number;
  ip: string;
  port: number;
  finished: number;
  network: string;
  summary: string;
}

// Deliberately excludes passwords, community strings and terminal input/output.
export class ProbeStore {
  private store?: relationalStore.RdbStore;
  private opening?: Promise<void>;

  async open(context: common.Context): Promise<void> {
    if (this.store) return;
    if (!this.opening) this.opening = this.initialize(context);
    try { await this.opening; } catch (err) { this.opening = undefined; throw new Error(String(err)); }
  }

  private async initialize(context: common.Context): Promise<void> {
    const database = await relationalStore.getRdbStore(context, { name: 'probe.db', securityLevel: relationalStore.SecurityLevel.S1 });
    await database.executeSql('CREATE TABLE IF NOT EXISTS snapshots (id INTEGER PRIMARY KEY AUTOINCREMENT, created INTEGER NOT NULL, ip TEXT NOT NULL, mask TEXT NOT NULL, gateway TEXT NOT NULL, dns TEXT NOT NULL, hosts TEXT NOT NULL, note TEXT NOT NULL)');
    await database.executeSql('CREATE TABLE IF NOT EXISTS devices (id INTEGER PRIMARY KEY AUTOINCREMENT, ip TEXT NOT NULL, port INTEGER NOT NULL, name TEXT NOT NULL, note TEXT NOT NULL, favorite INTEGER NOT NULL DEFAULT 1, UNIQUE(ip,port))');
    await database.executeSql('CREATE TABLE IF NOT EXISTS last_probe (slot INTEGER PRIMARY KEY, device_id TEXT NOT NULL)');
    await database.executeSql('CREATE TABLE IF NOT EXISTS device_checks (device_id INTEGER PRIMARY KEY, finished INTEGER NOT NULL, network TEXT NOT NULL, summary TEXT NOT NULL)');
    await database.executeSql('CREATE TRIGGER IF NOT EXISTS device_check_endpoint_changed AFTER UPDATE OF ip,port ON devices WHEN OLD.ip<>NEW.ip OR OLD.port<>NEW.port BEGIN DELETE FROM device_checks WHERE device_id=OLD.id; END');
    await database.executeSql('CREATE INDEX IF NOT EXISTS devices_recency ON devices(favorite DESC,id DESC)');
    const columns = await database.querySql('PRAGMA table_info(snapshots)');
    const names: string[] = [];
    try { while (columns.goToNextRow()) names.push(columns.getString(1)); } finally { columns.close(); }
    if (!names.includes('access_record')) await database.executeSql('ALTER TABLE snapshots ADD COLUMN access_record INTEGER NOT NULL DEFAULT 0');
    if (!names.includes('scan_start')) await database.executeSql("ALTER TABLE snapshots ADD COLUMN scan_start TEXT NOT NULL DEFAULT ''");
    if (!names.includes('scan_end')) await database.executeSql("ALTER TABLE snapshots ADD COLUMN scan_end TEXT NOT NULL DEFAULT ''");
    if (!names.includes('scan_complete')) await database.executeSql('ALTER TABLE snapshots ADD COLUMN scan_complete INTEGER NOT NULL DEFAULT 0');
    await database.executeSql('CREATE INDEX IF NOT EXISTS snapshots_recency ON snapshots(created DESC,id DESC)');
    await database.executeSql('CREATE TRIGGER IF NOT EXISTS snapshots_keep_recent AFTER INSERT ON snapshots BEGIN DELETE FROM snapshots WHERE id IN (SELECT id FROM snapshots ORDER BY created DESC,id DESC LIMIT -1 OFFSET 200); END');
    this.store = database;
  }

  async lastProbe(): Promise<string> {
    if (!this.store) return '';
    const rows = await this.store.querySql('SELECT device_id FROM last_probe WHERE slot = 1');
    try { return rows.goToNextRow() ? rows.getString(0) : ''; } finally { rows.close(); }
  }

  async saveLastProbe(deviceId: string): Promise<void> {
    if (!this.store) throw new Error('本地数据库尚未初始化');
    await this.store.executeSql('INSERT OR REPLACE INTO last_probe (slot, device_id) VALUES (1, ?)', [deviceId]);
  }

  async saveSnapshot(value: NetworkSnapshot): Promise<number> {
    if (!this.store) throw new Error('本地数据库尚未初始化');
    const row: relationalStore.ValuesBucket = { created: value.created, ip: value.ip, mask: value.mask, gateway: value.gateway, dns: value.dns, hosts: value.hosts, note: value.note.slice(0, 500), scan_start: value.scanStart, scan_end: value.scanEnd, access_record: value.accessRecord ? 1 : 0, scan_complete: value.scanComplete ? 1 : 0 };
    return this.store.insert('snapshots', row);
  }

  async snapshots(): Promise<NetworkSnapshot[]> {
    if (!this.store) throw new Error('本地数据库尚未初始化');
    const result = await this.store.querySql('SELECT id,created,ip,mask,gateway,dns,hosts,note,scan_start,scan_end,scan_complete,access_record FROM snapshots ORDER BY created DESC,id DESC LIMIT 200');
    const rows: NetworkSnapshot[] = [];
    try {
      while (result.goToNextRow()) rows.push({ id: result.getLong(0), created: result.getLong(1), ip: result.getString(2), mask: result.getString(3), gateway: result.getString(4), dns: result.getString(5), hosts: result.getString(6), note: result.getString(7), scanStart: result.getString(8), scanEnd: result.getString(9), scanComplete: result.getLong(10) === 1, accessRecord: result.getLong(11) === 1 });
    } finally { result.close(); }
    return rows;
  }

  async saveDevice(value: DeviceRecord): Promise<void> {
    if (!this.store) throw new Error('本地数据库尚未初始化');
    if (value.id > 0) {
      const conflict = await this.store.querySql(
        'SELECT id FROM devices WHERE ip=? AND port=? AND id<>? LIMIT 1',
        [value.ip, value.port, value.id]);
      try {
        if (conflict.goToNextRow()) {
          throw new Error(value.ip + ':' + value.port + ' 已被另一条设备档案使用');
        }
      } finally { conflict.close(); }
      await this.store.executeSql('UPDATE devices SET ip=?,port=?,name=?,note=? WHERE id=?',
        [value.ip, value.port, value.name.slice(0, 80), value.note.slice(0, 500), value.id]);
      return;
    }
    await this.store.executeSql('INSERT INTO devices (ip,port,name,note,favorite) VALUES (?,?,?,?,?) ON CONFLICT(ip,port) DO UPDATE SET name=excluded.name,note=excluded.note', [value.ip, value.port, value.name.slice(0, 80), value.note.slice(0, 500), value.favorite ? 1 : 0]);
  }

  async saveDeviceCheck(value: DeviceCheck): Promise<void> {
    if (!this.store) throw new Error('本地数据库尚未初始化');
    await this.store.executeSql(
      'INSERT INTO device_checks(device_id,finished,network,summary) SELECT id,?,?,? FROM devices WHERE id=? AND port=? AND ip=? ' +
      'ON CONFLICT(device_id) DO UPDATE SET finished=excluded.finished,network=excluded.network,summary=excluded.summary WHERE excluded.finished >= device_checks.finished',
      [value.finished, value.network, value.summary, value.deviceId, value.port, value.ip]);
  }

  async setFavorite(deviceId: number, favorite: boolean): Promise<void> {
    if (!this.store) throw new Error('本地数据库尚未初始化');
    await this.store.executeSql('UPDATE devices SET favorite=? WHERE id=?', [favorite ? 1 : 0, deviceId]);
  }

  async devices(favorites: boolean, limit: number): Promise<DeviceRecord[]> {
    const rows: DeviceRecord[] = [];
    await this.visitDevices(favorites, limit, async (batch: DeviceRecord[]): Promise<void> => { rows.push(...batch); });
    return rows;
  }

  async visitDevices(favorites: boolean, limit: number, visit: (batch: DeviceRecord[]) => Promise<void>): Promise<void> {
    if (!this.store) throw new Error('本地数据库尚未初始化');
    const result = await this.store.querySql("SELECT d.id,d.ip,d.port,d.name,d.note,d.favorite,COALESCE(c.finished,0),COALESCE(c.network,''),COALESCE(c.summary,'') FROM devices d LEFT JOIN device_checks c ON c.device_id=d.id WHERE (?=0 OR d.favorite=1) ORDER BY d.favorite DESC,d.id DESC LIMIT ?", [favorites ? 1 : 0, limit]);
    try {
      let batch: DeviceRecord[] = [];
      while (result.goToNextRow()) {
        batch.push({ id: result.getLong(0), ip: result.getString(1), port: result.getLong(2), name: result.getString(3), note: result.getString(4), favorite: result.getLong(5) === 1, checkedAt: result.getLong(6), checkedNetwork: result.getString(7), checkedSummary: result.getString(8) });
        if (batch.length === 32) {
          await visit(batch);
          batch = [];
        }
      }
      if (batch.length) await visit(batch);
    } finally { result.close(); }
  }
}
