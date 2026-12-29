"""Exercise SQL taken from the actual ArkTS store; does not replace on-device RDB tests."""
import json
import re
import sqlite3
import sys
from pathlib import Path
source = Path(sys.argv[1]).read_text()
commands = re.findall(r"executeSql\((['\"])(.*?)\1", source)
sql = [body for _, body in commands]
connection = sqlite3.connect(':memory:')
for statement in sql:
    if statement.startswith('CREATE TABLE'):
        connection.execute(statement)
legacy_snapshot = (0, '192.168.98.42', '255.255.252.0', '192.168.99.1',
                   '1.1.1.1', '[]', '升级前的接入记录')
connection.execute(
    'INSERT INTO snapshots (created,ip,mask,gateway,dns,hosts,note) VALUES (?,?,?,?,?,?,?)',
    legacy_snapshot)
# Exercise upgrading the initial table without scan metadata.
for statement in sql:
    if statement.startswith('ALTER TABLE'):
        connection.execute(statement)
columns = {row[1] for row in connection.execute('PRAGMA table_info(snapshots)')}
assert {'scan_start','scan_end','scan_complete'} <= columns
listing = next(s for s in re.findall(r"querySql\('([^']+)'", source) if s.startswith('SELECT id,created'))
legacy_rows = connection.execute(listing).fetchall()
assert len(legacy_rows) == 1
assert legacy_rows[0][1:] == legacy_snapshot + ('', '', 0, 0)

for statement in sql:
    if statement.startswith(('CREATE INDEX', 'CREATE TRIGGER')):
        connection.execute(statement)
        connection.execute(statement)
for i in range(201):
    connection.execute('INSERT INTO snapshots (created,ip,mask,gateway,dns,hosts,note,scan_start,scan_end,scan_complete) VALUES (?,?,?,?,?,?,?,?,?,?)', (i,'192.168.98.42','255.255.252.0','192.168.99.1','1.1.1.1',json.dumps([]),"Room A's switch",'192.168.98.1','192.168.98.254',1))
assert connection.execute('SELECT COUNT(*) FROM snapshots').fetchone()[0] == 200
assert connection.execute('SELECT MIN(created) FROM snapshots').fetchone()[0] == 1
late = connection.execute("INSERT INTO snapshots(created,ip,mask,gateway,dns,hosts,note) VALUES (0,'','','','','[]','late')")
assert late.lastrowid > 0
assert all(row[0] != late.lastrowid for row in connection.execute(listing))
assert connection.execute('SELECT count(*),min(created),max(created) FROM snapshots').fetchone() == (200,1,200)
# If retention fails, the same insert statement must leave neither an extra nor a missing row.
connection.execute("CREATE TRIGGER simulate_retention_failure BEFORE DELETE ON snapshots BEGIN SELECT RAISE(ABORT, 'test'); END")
try:
    connection.execute("INSERT INTO snapshots(created,ip,mask,gateway,dns,hosts,note) VALUES (201,'','','','','[]','test')")
except sqlite3.IntegrityError:
    pass
else:
    raise AssertionError('Retention failure must abort the INSERT')
assert connection.execute('SELECT count(*),min(created),max(created) FROM snapshots').fetchone() == (200,1,200)
connection.execute('DROP TRIGGER simulate_retention_failure')
# Legacy rows retain their original metadata defaults. Equal timestamps use the
# row ID in both retention and listing so the newest insert remains visible.
connection.execute('DELETE FROM snapshots')
connection.executemany(
    "INSERT INTO snapshots(created,ip,mask,gateway,dns,hosts,note) VALUES (42,'','','','','[]',?)",
    [(str(i),) for i in range(201)])
rows = connection.execute(listing).fetchall()
assert len(rows) == 200
assert [row[7] for row in rows] == [str(i) for i in range(200, 0, -1)]
assert all(row[8:] == ('', '', 0, 0) for row in rows)
connection.execute('UPDATE snapshots SET access_record=1 WHERE id=?', (rows[0][0],))
assert [r[0] for r in connection.execute(listing) if r[11]] == [rows[0][0]]

upsert = next(s for s in sql if s.startswith('INSERT INTO devices'))
connection.execute(upsert, ('192.168.99.1',80,'Switch','first',1))
connection.execute(upsert, ('192.168.99.1',80,'Switch renamed',"note with 'quotes'",0))
assert connection.execute('SELECT COUNT(*) FROM devices').fetchone()[0] == 1
assert connection.execute('SELECT name,note,favorite FROM devices').fetchone() == ('Switch renamed',"note with 'quotes'",1)
favorite = next(s for s in sql if s.startswith('UPDATE devices SET favorite='))
device_id = connection.execute('SELECT id FROM devices').fetchone()[0]
connection.execute(favorite, (0, device_id))
assert connection.execute('SELECT favorite FROM devices').fetchone() == (0,)
check = ''.join(re.search(r"'(INSERT INTO device_checks.+?)' \+\s*'(ON CONFLICT\(device_id\).+?)'", source).groups())
read = re.search(r'"(SELECT d.id.+?)"', source)[1]
assert connection.execute(read, (0, 1000)).fetchone()[-3:] == (0, '', '')
connection.execute(check, [100, 'LAN A', 'TCP 80 refused', device_id, 80, '192.168.99.1'])
connection.execute(check, [200, 'LAN B', 'Wrong port', device_id, 443, '192.168.99.1'])
connection.execute(check, [50, 'LAN B', 'Late older result', device_id, 80, '192.168.99.1'])
connection.execute(check, [300, 'LAN C', 'Missing device', device_id + 99, 80, '192.168.99.1'])
connection.execute(upsert, ['192.168.99.1', 80, 'Renamed again', 'latest', 1])
assert connection.execute(read, (0, 1000)).fetchone() == (
    device_id, '192.168.99.1', 80, 'Renamed again', 'latest', 0, 100, 'LAN A', 'TCP 80 refused')
connection.execute(check, [350, 'LAN D', 'TCP 80 open', device_id, 80, '192.168.99.1'])
assert connection.execute(read, (0, 1000)).fetchone()[-4:] == (0, 350, 'LAN D', 'TCP 80 open')
assert connection.execute('SELECT COUNT(*) FROM device_checks').fetchone() == (1,)
assert not any('password' in col[1] or 'community' in col[1] for table in ('snapshots','devices','device_checks') for col in connection.execute('PRAGMA table_info('+table+')'))
save_probe = next(s for s in sql if s.startswith('INSERT OR REPLACE INTO last_probe'))
read_probe = 'SELECT device_id FROM last_probe WHERE slot = 1'
assert read_probe in source
assert connection.execute(read_probe).fetchone() is None
connection.execute(save_probe, ('AA:BB:CC:DD:EE:01',))
connection.execute(save_probe, ('AA:BB:CC:DD:EE:02',))
assert connection.execute(read_probe).fetchall() == [('AA:BB:CC:DD:EE:02',)]
before = connection.execute(read, (0, 1000)).fetchall()
connection.executemany(upsert, [('192.0.2.1', 10000+i, '设备', str(i), 1) for i in range(501)])
after = connection.execute(read, (0, 1000)).fetchall()
assert len(after) == len(before)+501 and after[-len(before):] == before
assert [r[4] for r in after[:501]] == [str(i) for i in reversed(range(501))]
print('PASS: initial-schema migration, atomic 200-record history, parameterized notes, device identity/favorite and last-check retention, no credential columns')

assert connection.execute(read, (0, 26)).fetchall() == after[:26]
assert connection.execute(read, (0, 51)).fetchall() == after[:51]
assert connection.execute(read, (1, 502)).fetchall() == after[:501]
assert connection.execute(read, (0, -1)).fetchall() == after

edit = next(s for s in sql if s.startswith('UPDATE devices SET ip='))
connection.execute(edit, ('192.168.99.2',80,'Moved','note',device_id))
assert connection.execute('SELECT ip, favorite FROM devices WHERE id=?', (device_id,)).fetchone() == ('192.168.99.2',0)
assert connection.execute('SELECT COUNT(*) FROM device_checks').fetchone() == (0,)
connection.execute(check, [400, 'LAN D', 'stale', device_id, 80, '192.168.99.1'])
assert connection.execute('SELECT COUNT(*) FROM device_checks').fetchone() == (0,)

connection.execute(check, [500, 'LAN D', 'current', device_id, 80, '192.168.99.2'])
try:
    connection.execute(edit, ('192.0.2.1',10000,'Duplicate','note',device_id))
except sqlite3.IntegrityError:
    pass
else:
    raise AssertionError('duplicate endpoint accepted')
assert connection.execute('SELECT ip,port,name FROM devices WHERE id=?', (device_id,)).fetchone() == ('192.168.99.2',80,'Moved')
assert connection.execute('SELECT summary FROM device_checks WHERE device_id=?', (device_id,)).fetchone() == ('current',)

conflict_query = re.search(r"querySql\(\s*'(SELECT id FROM devices WHERE ip=[^']+)'", source)[1]
assert connection.execute(conflict_query, ('192.0.2.1',10000,device_id)).fetchone() is not None
assert connection.execute(conflict_query, ('192.168.99.2',80,device_id)).fetchone() is None
assert connection.execute(conflict_query, ('192.0.2.1',9999,device_id)).fetchone() is None
