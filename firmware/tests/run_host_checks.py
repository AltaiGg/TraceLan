"""Run portable checks against production sources; hardware behavior remains unverified."""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--app', type=Path, required=True, help='HarmonyOS app project')
parser.add_argument('--node', default='node')
parser.add_argument('--idf', type=Path, default=Path('/Users/zhonghao/esp/esp-idf'))
args = parser.parse_args()
root = Path(__file__).resolve().parent.parent
app = args.app.resolve()

passed = 0

def run(command, cwd=root):
    global passed
    subprocess.run([str(part) for part in command], cwd=cwd, check=True)
    if command[0] != 'cc':
        passed += 1

with tempfile.TemporaryDirectory(prefix='probe-host-checks-') as temp:
    for name in ('access_history', 'job_queue', 'read_snapshot', 'mtu_search', 'cdp_parser', 'probe_frame', 'trace_packets', 'dhcp_probe_packets', 'lldp_cache', 'lldp_parser', 'button_state', 'http_title', 'ip_range', 'ip_validation', 'net_packets', 'snmp_codec', 'ssdp_parser'):
        binary = Path(temp) / name
        run(['cc', '-std=c11', '-g', '-fsanitize=address,undefined',
             '-fno-omit-frame-pointer', '-I', root / 'main',
             root / 'tests' / (name + '_test.c'), root / 'main' / (name + '.c'),
             '-o', binary])
        run([binary])
    monitor = (root / 'main/lldp_monitor.c').read_text()
    receive = monitor[monitor.index('static SemaphoreHandle_t lock;'):monitor.index('int lldp_monitor_json(')]
    (Path(temp) / 'lldp_monitor_receive.inc').write_text(receive)
    binary = Path(temp) / 'lldp_monitor_epoch'
    run(['cc', '-std=c11', '-fsanitize=address,undefined', '-I', temp, '-I', root / 'main',
         root / 'tests/lldp_monitor_epoch_test.c', root / 'main/lldp_cache.c', '-o', binary])
    run([binary])
    binary = Path(temp) / 'dns_a'
    run(['cc', '-std=c11', '-fsanitize=address,undefined', '-I', root / 'main', root / 'tests/dns_a_test.c', root / 'main/net_packets.c', '-o', binary])
    run([binary])
    binary = Path(temp) / 'probe_json'
    cjson = args.idf / 'components/json/cJSON'
    run(['cc', '-std=c11', '-Wno-deprecated-declarations', '-fsanitize=address,undefined', '-I', root / 'main', '-I', cjson,
         root / 'tests/probe_json_test.c', root / 'main/probe_json.c', cjson / 'cJSON.c', '-lm', '-o', binary])
    run([binary])
    # Compile the production dispatcher prefix and reply path without unrelated ESP drivers.
    dispatch = (root / 'main/probe_dispatch.c').read_text()
    branch = dispatch[dispatch.index('int probe_dispatch('):dispatch.index(' if(request->command==0x13)')]
    assert 'request->command==0x0b' in branch
    (Path(temp) / 'history_dispatch.inc').write_text(branch + 'return -1;\n' + dispatch[dispatch.index('\nreply:'):])
    binary = Path(temp) / 'access_wire'
    run(['cc', '-std=c11', '-fsanitize=address,undefined', '-I', temp, '-I', root / 'main', '-I', cjson,
         root / 'tests/access_wire.c', root / 'main/probe_json.c', root / 'main/probe_frame.c',
         root / 'main/access_history.c', cjson / 'cJSON.c', '-lm', '-o', binary])
    run([args.node, root / 'tests/access_wire.cjs', binary], cwd=app)
    gatt = (root / 'main/probe_gatt.c').read_text()
    (Path(temp) / 'session_gatt.inc').write_text(gatt[gatt.index('uint16_t probe_tx_handle;'):])
    binary = Path(temp) / 'gatt_session'
    run(['cc', '-std=c11', '-fsanitize=address,undefined', '-I', temp, '-I', root / 'main', '-I', cjson,
         root / 'tests/gatt_session_test.c', root / 'main/probe_json.c', root / 'main/probe_frame.c',
         root / 'main/access_history.c', root / 'main/probe_rx.c', root / 'main/probe_replay.c',
         cjson / 'cJSON.c', '-lm', '-o', binary])
    run([binary])
    binary = Path(temp) / 'probe_replay'
    run(['cc', '-std=c11', '-fsanitize=address,undefined', '-I', root / 'main', root / 'tests/probe_replay_test.c', root / 'main/probe_replay.c', root / 'main/probe_frame.c', '-o', binary])
    run([binary])
    binary = Path(temp) / 'probe_rx'
    run(['cc', '-std=c11', '-fsanitize=address,undefined', '-I', root / 'main',
         root / 'tests/probe_rx_test.c', root / 'main/probe_rx.c', root / 'main/probe_frame.c', '-o', binary])
    run([binary])
    binary = Path(temp) / 'mtu_packets'
    run(['cc', '-std=c11', '-fsanitize=address,undefined', '-I', root / 'main',
         root / 'tests/mtu_packets_test.c', root / 'main/mtu_packets.c', root / 'main/trace_packets.c', '-o', binary])
    run([binary])
    binary = Path(temp) / 'dhcp_frames'
    run(['cc', '-std=c11', '-fsanitize=address,undefined', '-I', root / 'main',
         root / 'tests/dhcp_probe_frames_test.c', root / 'main/dhcp_probe_frames.c', root / 'main/dhcp_probe_packets.c', '-o', binary])
    run([binary])
    binary = Path(temp) / 'nbns_packets'
    run(['cc', '-std=c11', '-fsanitize=address,undefined', '-I', root / 'main',
         root / 'tests/nbns_packets_test.c', root / 'main/net_packets.c', '-o', binary])
    run([binary])
    for mode in ('assertions_on', 'assertions_off'):
        binary = Path(temp) / ('admission_' + mode)
        options = ['-DADMISSION_ASSERTIONS_OFF'] if mode == 'assertions_off' else []
        run(['cc', '-std=c11', '-pthread', *options, '-I', root / 'tests/host_freertos',
             '-I', root / 'main', root / 'tests/tool_admission_test.c', root / 'main/tool_admission.c', '-o', binary])
        run([binary])
run([sys.executable, root / 'tests/traffic_stats_test.py'])
run([sys.executable, root / 'tests/lease_read_test.py'])
run([sys.executable, root / 'tests/http_result_test.py', args.idf])
run([sys.executable, root / 'tests/port_page_test.py'])
run([sys.executable, root / 'tests/snmp_result_test.py', args.idf])
run([sys.executable, root / 'tests/identify_command_test.py', args.idf])
run([sys.executable, root / 'tests/dhcp_offer_window_test.py', args.idf])
run([sys.executable, root / 'tests/ble_advertising_test.py'])
run([sys.executable, root / 'tests/hotspot_idle_test.py'])
run([sys.executable, root / 'tests/arp_scan_failure_test.py'])
run([sys.executable, root / 'tests/net_config_precheck_test.py', args.idf])
run([sys.executable, root / 'tests/store_sql_test.py',
     app / 'entry/src/main/ets/common/ProbeStore.ets'])
run([args.node, 'tests/network_math_test.cjs'], cwd=app)
run([args.node, 'tests/snmp_interfaces_test.cjs'], cwd=app)
run([args.node, 'tests/reconnect_test.cjs'], cwd=app)
run([args.node, 'tests/ble_session_test.cjs'], cwd=app)
run([args.node, 'tests/report_test.cjs'], cwd=app)
run([args.node, 'tests/mac_identity_test.cjs'], cwd=app)
run([args.node, 'tests/identity_evidence_test.cjs'], cwd=app)
run([args.node, 'tests/bridge_mib_test.cjs'], cwd=app)
run([args.node, 'tests/lldp_read_test.cjs'], cwd=app)
run([sys.executable, root / 'tests/lldp_listen_test.py'])
run([args.node, 'tests/dhcp_read_test.cjs'], cwd=app)
run([args.node, 'tests/trace_read_test.cjs'], cwd=app)
run([args.node, 'tests/arp_queue_test.cjs'], cwd=app)
run([args.node, 'tests/tcp_queue_test.cjs'], cwd=app)
run([args.node, 'tests/mtu_read_test.cjs'], cwd=app)
run([args.node, 'tests/rtsp_test.cjs'], cwd=app)
run([args.node, 'tests/probe_frame_test.cjs'], cwd=app)
run([args.node, 'tests/probe_transport_test.cjs'], cwd=app)
run([args.node, 'tests/queued_ping_test.cjs'], cwd=app)
run([args.node, 'tests/health_display_test.cjs'], cwd=app)
run([sys.executable, root / 'tests/health_target_test.py'])
run([sys.executable, root / 'tests/health_command_test.py'])
run([sys.executable, root / 'tests/config_command_test.py'])
run([args.node, 'tests/management_check_test.cjs'], cwd=app)
run([sys.executable, root / 'tests/dns_check_test.py'])
print(f'PASS: {passed} host checks (admission checked with assertions on/off). Does not verify BLE, phone storage, or live networking.')
