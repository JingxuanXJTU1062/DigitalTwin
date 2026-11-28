import importlib.util
import io
from contextlib import redirect_stdout
from pathlib import Path
import struct
import unittest

path = Path(__file__).resolve().parents[2] / 'mcu_wifi_listener.py'
spec = importlib.util.spec_from_file_location('listener', path)
listener = importlib.util.module_from_spec(spec)
spec.loader.exec_module(listener)


class MotorClientTests(unittest.TestCase):
    def snapshot(self):
        regs = [0] * 43
        regs[0] = 0x0101
        regs[2] = 0x30  # HALL03 and motor link independently online
        regs[24:30] = [1000, 2000, 10, 20, 30, 0]
        regs[30:43] = [300, 2000, 55536, 0, 63536, 0x1F, 65535, 3,
                       10, 20, 30, 40, 50]
        return regs

    def test_signed_actual_rpm_and_original_sensor_data(self):
        data = listener.decode_signal_registers(self.snapshot())
        self.assertEqual(data['motor']['rpm'], [30.0, 200.0, -1000.0, 0.0, -200.0])
        self.assertEqual(data['motor']['valid'], [True] * 5)
        self.assertEqual(data['i_hall01']['dist3'], 30)
        self.assertEqual(data['motor']['age_ms'], [10, 20, 30, 40, 50])

    def test_dead_motor_is_not_displayed_as_zero_rpm(self):
        regs = self.snapshot()
        regs[35] = 0x17
        out = io.StringIO()
        with redirect_stdout(out):
            listener._print_modbus_snapshot(listener.decode_signal_registers(regs), 0)
        self.assertIn('M4=无反馈', out.getvalue())
        self.assertIn('M1=30.0RPM', out.getvalue())

    def test_offline_link_overrides_individual_valid_bits(self):
        regs = self.snapshot()
        regs[2] = 0x10
        data = listener.decode_signal_registers(regs)
        self.assertFalse(data['motor']['_valid'])
        self.assertEqual(data['motor']['valid'], [False] * 5)

    def test_unknown_protocol_rejected(self):
        regs = self.snapshot()
        regs[0] = 0x0200
        with self.assertRaises(listener.ModbusProtocolError):
            listener.decode_signal_registers(regs)

    def test_read_request_fetches_all_43_registers(self):
        client = listener.ModbusTcpClient()
        calls = []
        def exchange(function, payload):
            calls.append((function, payload))
            return bytes([4, 86]) + bytes(86)
        client.exchange = exchange
        self.assertEqual(len(client.read_input_registers()), 43)
        self.assertEqual(calls, [(4, b'\x00\x00\x00\x2b')])

    def test_blade_rpm_age_and_valid_zero(self):
        regs = self.snapshot() + [50536, 500, 19, 1]
        data = listener.decode_signal_registers(regs)
        self.assertEqual(data['blade']['rpm'], -1500.0)
        self.assertTrue(data['blade']['valid'])
        self.assertEqual(data['motor']['rpm'][0], 30.0)
        regs[43] = 0
        out = io.StringIO()
        with redirect_stdout(out):
            listener._print_modbus_snapshot(listener.decode_signal_registers(regs), 0)
        self.assertIn('刀片电机实测=0.0RPM', out.getvalue())
        regs[44] = 501
        self.assertFalse(listener.decode_signal_registers(regs)['blade']['valid'])
        regs[44], regs[46] = 0, 0x81
        self.assertFalse(listener.decode_signal_registers(regs)['blade']['valid'])

    def test_blade_read_uses_47_registers_when_supported(self):
        sock = RegisterSocket([bytes([4, 94]) + bytes(94)])
        client = listener.ModbusTcpClient(sock=sock)
        self.assertEqual(len(client.read_signal_registers()), 47)
        self.assertEqual(sock.quantities, [47])

    def test_legacy_register_count_selected_after_illegal_address(self):
        legacy_response = bytes([4, 86]) + bytes(86)
        sock = RegisterSocket([b'\x84\x02', legacy_response, legacy_response])
        client = listener.ModbusTcpClient(sock=sock)
        self.assertEqual(len(client.read_signal_registers()), 43)
        self.assertEqual(len(client.read_signal_registers()), 43)
        self.assertEqual(sock.quantities, [47, 43, 43])

    def test_other_modbus_exception_does_not_trigger_legacy_mode(self):
        sock = RegisterSocket([b'\x84\x03'])
        client = listener.ModbusTcpClient(sock=sock)
        with self.assertRaises(listener.ModbusProtocolError):
            client.read_signal_registers()
        self.assertEqual(sock.quantities, [47])


class RegisterSocket:
    def __init__(self, responses):
        self.responses = iter(responses)
        self.quantities = []
        self.pending = b''

    def sendall(self, request):
        self.quantities.append(int.from_bytes(request[10:12], 'big'))
        pdu = next(self.responses)
        self.pending = request[:4] + struct.pack('>HB', 1 + len(pdu), 1) + pdu

    def recv(self, length):
        data, self.pending = self.pending[:length], self.pending[length:]
        return data


if __name__ == '__main__':
    unittest.main()
