"""Offline inventory only. Does not certify deployment or functional acceptance."""
from pathlib import Path
from hashlib import sha256
import argparse, json, re, struct, zipfile

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--app', type=Path, required=True)
args = parser.parse_args()
ledger = json.loads((root/'progress.json').read_text())
status = (root/'CURRENT-STATUS.md').read_text()
plan = Path(ledger['source']).read_text()
scope = plan.split('### P0 核心',1)[1].split('### P3 ',1)[0]
priority = 'P0'
expected = []
for line in scope.splitlines():
    if line.startswith('### P'):
        priority = line.split()[1]
    elif line.startswith('| '):
        name = line.split('|')[1].strip().replace('**','')
        if name != '工具':
            expected.append((priority,name))
actual = [(r['priority'],r['requirement']) for r in ledger['requirements']]
if actual != expected or len(set(actual)) != 32:
    raise ValueError((set(expected)-set(actual), set(actual)-set(expected), 'check order and duplicates'))
statuses = {
    'user_verified': '用户曾验证',
    'partial_user_verified': '用户曾部分验证',
    'implemented_pending_validation': '已实现、待验证',
    'partial_implemented_pending_validation': '部分实现、待验证',
}
counts = {priority: dict.fromkeys(statuses, 0) for priority in ('P0','P1','P2')}
for item in ledger['requirements']:
    if not item['evidence'] or item['status'] not in statuses:
        raise ValueError(item['requirement'])
    counts[item['priority']][item['status']] += 1
print('PASS: 32 P0-P2 rows match original plan in priority and order')
for priority, states in counts.items():
    print(priority + ' ' + ' / '.join(f'{label} {states[key]}' for key,label in statuses.items()))
print('Recorded user verification may refer to an earlier deployment.')
build = root/'build'
flash_lines = (build/'flash_args').read_text().splitlines()
idf_manifest = json.loads((build/'flasher_args.json').read_text())
options = flash_lines[0].split()
expected_options = idf_manifest['write_flash_args']
if (len(options) != len(expected_options) or
    sorted(zip(options[::2], options[1::2])) != sorted(zip(expected_options[::2], expected_options[1::2]))):
    raise ValueError('flash settings differ from ESP-IDF manifest')
if idf_manifest['extra_esptool_args']['chip'] != 'esp32s3':
    raise ValueError('unexpected target chip')
images = {}
image_sizes = {}
flash_files = {}
for row in flash_lines[1:]:
    if not row.strip():
        continue
    offset, path = row.split()
    if offset in flash_files:
        raise ValueError('duplicate flash offset: '+offset)
    flash_files[offset] = path
    blob = (build/path).read_bytes()
    digest = sha256(blob).hexdigest()
    if f'| `{offset}` | `build/{path}` | {len(blob)} | `{digest}` |' not in status:
        raise ValueError('stale image row: '+path)
    images[offset] = digest
    image_sizes[int(offset, 16)] = len(blob)
if flash_files != idf_manifest['flash_files'] or set(images) != {'0x0','0x8000','0xf000','0x20000'}:
    raise ValueError('flash offsets/files differ from expected ESP32-S3 layout')
table = (build/flash_files['0x8000']).read_bytes()
partitions = {}
for position in range(0, len(table), 32):
    magic, kind, subtype, offset, size = struct.unpack_from('<HBBII', table, position)
    if magic in (0xffff, 0xebeb):
        break
    if magic != 0x50aa or not size or offset % 4096 or size % 4096 or offset in partitions:
        raise ValueError('invalid partition table entry')
    partitions[offset] = (kind, subtype, size)
flash_size = dict(zip(options[::2], options[1::2]))['--flash_size']
if not re.fullmatch(r'[1-9][0-9]*MB', flash_size):
    raise ValueError('expected an explicit flash capacity')
flash_capacity = int(flash_size[:-2])*1024*1024
previous_end = 0x9000
for offset, (_, _, size) in sorted(partitions.items()):
    if offset < previous_end or offset + size > flash_capacity:
        raise ValueError(f'overlapping or out-of-flash partition at {offset:#x}')
    previous_end = offset + size
limits = {0: 0x8000, 0x8000: min(partitions)-0x8000}
for offset, expected_type in ((0xf000, (1, 0)), (0x20000, (0, 0x10))):
    entry = partitions.get(offset)
    if entry is None or entry[:2] != expected_type:
        raise ValueError(f'unexpected partition at {offset:#x}')
    limits[offset] = entry[2]
for offset, size in image_sizes.items():
    erase_size = (size + 4095) // 4096 * 4096
    if not 0 < erase_size <= limits[offset]:
        raise ValueError(f'image at {offset:#x} exceeds partition capacity')
print('PASS: bootloader, partition table, OTA data and app fit the flash layout including sector erase boundaries')
hap = args.app/'entry/build/default/outputs/default/entry-default-signed.hap'
with zipfile.ZipFile(hap) as archive:
    if archive.testzip() or 'ets/modules.abc' not in archive.namelist():
        raise ValueError('invalid HAP archive')
    module = json.loads(archive.read('module.json'))
    app_info = module['app']
    entry = module['module']
    if (app_info['bundleName'], entry['name'], entry['type'], entry['mainElement']) != (
        'com.zhonghao.esp32probe', 'entry', 'entry', 'EntryAbility'
    ):
        raise ValueError('unexpected HAP application or entry module')
    print(f"PASS: HAP {app_info['bundleName']} {app_info['versionName']} ({app_info['versionCode']})")
for key, digest, label in [('firmware',images['0x20000'],'ESP32 固件'),('app',sha256(hap.read_bytes()).hexdigest(),'鸿蒙签名包')]:
    hashes = ledger['deployment'][key+'_sha256']
    row = next(line for line in status.splitlines() if line.startswith('| '+label+' '))
    deployed = hashes['deployed']
    if hashes['candidate'] != digest or re.findall(r'`([0-9a-f]{12}|[0-9a-f]{64})`',row) != [deployed,digest]:
        raise ValueError('stale deployment table: '+key)
    if key == 'app':
        receipt_pattern = r'签名包 ([0-9a-f]{12}) 覆盖安装成功'
        notes_pattern = r'手机签名包 ([0-9a-f]{12}) 已覆盖安装并启动'
    else:
        receipt_pattern = r'烧录 ([0-9a-f]{8,64}) 版'
        notes_pattern = r'固件 ([0-9a-f]{12,64}) 已部署'
    receipt = re.search(receipt_pattern, ledger['deployment'][key])
    notes = re.search(notes_pattern, status)
    if not receipt or not notes or not all(deployed.startswith(match[1]) for match in (receipt, notes)):
        raise ValueError('deployment digest differs from recorded receipts: '+key)
    relation = ('same artifact' if deployed == digest else
                'matching prefix only' if digest.startswith(deployed) else 'different artifacts')
    print(f'{label} SHA-256: last recorded deployment {deployed[:12]}, candidate {digest[:12]} ({relation})')
print('PASS: flash manifest, HAP archive and candidate hashes match both records. Device state not tested.')
