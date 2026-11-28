"""Run native protocol tests without boards. Requires zig, gcc or clang on PATH.

Example: python run_telemetry_tests.py --cc C:/tools/zig/zig.exe
Build products are written to a temporary directory, never the source tree.
"""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[3]
ORIGINAL = ROOT / '原机代码/2_去鳞'
MOTOR_FEEDBACK = ROOT / '原机代码/shared/motor_feedback'
BLADE_ORIGINAL = ROOT / '原机代码/4_开膛去内脏'
HALL = ROOT / 'xiaweiji/F407HALL03'
CHULIAO = ROOT / 'xiaweiji/F103chuliao05'
GATEWAY = ROOT / 'WiFi/F407_04'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default=shutil.which('zig') or shutil.which('gcc') or shutil.which('clang'))
    parser.add_argument('--include-legacy', action='store_true',
                        help='Also run the two independently failing pre-existing suites')
    args = parser.parse_args()
    if not args.cc:
        parser.error('Pass --cc with the path to zig, gcc or clang')
    compiler = [args.cc] + (['cc'] if Path(args.cc).stem == 'zig' else [])
    suites = [
        ('motor_frame', ORIGINAL, [str(MOTOR_FEEDBACK)], ['tests/test_motor_frame.c']),
        ('motor_poll', ORIGINAL, [str(MOTOR_FEEDBACK)], ['tests/test_motor_poll.c', str(MOTOR_FEEDBACK / 'motor_poll.c')]),
        ('motor_uart_rx', ORIGINAL, [str(MOTOR_FEEDBACK)], ['tests/test_motor_uart_rx.c']),
        ('descale_control', ORIGINAL, ['tests/host', 'BSP', str(MOTOR_FEEDBACK)], ['tests/test_descale_control.c']),
        ('motor_rx', HALL, ['tests/host', 'Core/Inc'], ['tests/test_motor_rx.c', 'Core/Src/motor_rx.c']),
        ('motor_gateway', GATEWAY, ['tests/host', 'User/usart_protocol', 'User/Modbus'],
         ['tests/test_motor_gateway.c', 'User/usart_protocol/usart_protocol.c', 'User/Modbus/modbus_tcp_server.c']),
        ('blade_gateway', GATEWAY, ['tests/host', 'User/usart_protocol', 'User/Modbus'],
         ['tests/test_blade_gateway.c', 'User/usart_protocol/usart_protocol.c', 'User/Modbus/modbus_tcp_server.c']),
        ('blade_poll', BLADE_ORIGINAL, ['BSP', str(MOTOR_FEEDBACK)],
         ['tests/test_blade_poll.c', 'BSP/blade_poll.c', str(MOTOR_FEEDBACK / 'motor_poll.c')]),
        ('blade_batch', CHULIAO, ['Core/Inc', str(GATEWAY / 'tests/host')],
         ['tests/test_blade_batch.c', 'Core/Src/usart_protocol.c', 'Core/Src/hall_bridge.c',
          'Core/Src/blade_rx.c']),
        ('blade_pipeline', GATEWAY,
         ['tests/host', 'User/usart_protocol', str(BLADE_ORIGINAL / 'BSP'), str(CHULIAO / 'Core/Inc'),
          str(MOTOR_FEEDBACK)],
         ['tests/test_blade_pipeline.c', str(BLADE_ORIGINAL / 'BSP/blade_poll.c'),
          str(MOTOR_FEEDBACK / 'motor_poll.c'),
          str(CHULIAO / 'Core/Src/blade_rx.c'), 'User/usart_protocol/usart_protocol.c']),
        ('motor_pipeline', GATEWAY,
         ['tests/host', str(HALL / 'tests/host'), str(HALL / 'Core/Inc'),
          str(MOTOR_FEEDBACK), 'User/usart_protocol', 'User/Modbus'],
         ['tests/test_motor_pipeline.c', str(MOTOR_FEEDBACK / 'motor_poll.c'), str(HALL / 'Core/Src/motor_rx.c'),
          'User/usart_protocol/usart_protocol.c', 'User/Modbus/modbus_tcp_server.c']),
        ('protocol_freshness', GATEWAY, ['tests/host', 'User/usart_protocol'],
         ['tests/test_protocol_freshness.c', 'tests/host/hal_tick.c', 'User/usart_protocol/usart_protocol.c']),
        ('modbus_tcp_server', GATEWAY, ['User/Modbus'],
         ['tests/test_modbus_tcp_server.c', 'User/Modbus/modbus_tcp_server.c']),
        ('esp8266_at_events', GATEWAY, ['User/ESP8266'],
         ['tests/test_esp8266_at_events.c', 'User/ESP8266/esp8266_at_events.c']),
    ]
    if args.include_legacy:
        suites += [
            ('esp8266_ipd', GATEWAY, ['User/ESP8266'],
             ['tests/test_esp8266_ipd.c', 'User/ESP8266/esp8266_ipd.c']),
            ('hall03_frame', HALL, ['Core/Inc'], ['tests/test_hall03_frame.c', 'Core/Src/hall03_frame.c']),
        ]
    failed = []
    with tempfile.TemporaryDirectory(prefix='digitaltwin-telemetry-', ignore_cleanup_errors=True) as out:
        for name, cwd, includes, sources in suites:
            exe = str(Path(out) / (name + ('.exe' if sys.platform == 'win32' else '')))
            cmd = compiler + ['-std=c99']
            for include in includes:
                cmd += ['-I', include]
            cmd += sources + ['-o', exe]
            result = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
            if result.returncode == 0:
                result = subprocess.run([exe], cwd=cwd, capture_output=True, text=True, timeout=30)
            print(f'{name}: {"PASS" if result.returncode == 0 else "FAIL"}', flush=True)
            if result.returncode:
                print(result.stdout + result.stderr)
                failed.append(name)
    result = subprocess.run([sys.executable, '-m', 'unittest', 'discover', '-s', str(GATEWAY / 'tests'),
                             '-p', 'test_motor_client.py', '-v'])
    if result.returncode:
        failed.append('motor_client')
    contracts = [MOTOR_FEEDBACK / 'motor_frame.h', HALL / 'Core/Inc/motor_frame.h',
                 GATEWAY / 'User/usart_protocol/motor_frame.h']
    if len({p.read_bytes() for p in contracts}) != 1:
        failed.append('wire_contract_copies')
    blade_contracts = [BLADE_ORIGINAL / 'BSP/blade_frame.h', CHULIAO / 'Core/Inc/blade_frame.h',
                       GATEWAY / 'User/usart_protocol/blade_frame.h']
    if len({p.read_bytes() for p in blade_contracts}) != 1:
        failed.append('blade_wire_contract_copies')
    print('Result: ' + (f'FAIL {failed}' if failed else f'{len(suites)} C suites and Python tests PASS'))
    return bool(failed)


if __name__ == '__main__':
    sys.exit(main())
