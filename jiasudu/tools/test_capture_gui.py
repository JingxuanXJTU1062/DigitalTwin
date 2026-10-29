import queue
import json
import struct
import tempfile
import threading
import unittest
from pathlib import Path
from unittest.mock import patch
import capture_gui
from test_stream import frame, meta, xyz


class CaptureWorkflow(unittest.TestCase):
    def setUp(self):
        self.cache = Path(__file__).resolve().parent/'.cache'
        self.cache.mkdir(exist_ok=True)
    def run_capture(self, payload, base):
        app = capture_gui.CaptureApp.__new__(capture_gui.CaptureApp)
        app.events = queue.Queue()
        app.stop_event = threading.Event()

        class FakeSerial:
            def set_buffer_size(self, **kwargs):
                self.buffer_request = kwargs

            def __enter__(self):
                return self

            def __exit__(self, *args):
                pass

            def read(self, size):
                app.stop_event.set()
                return payload

        with patch.object(capture_gui, 'HERE', base/'tools'), \
             patch.object(capture_gui.serial, 'Serial', return_value=FakeSerial()) as port:
            app.record('COM_TEST', 10)
            self.assertEqual(port.call_args.args, ('COM_TEST', 115200))
            self.assertEqual(port.call_args.kwargs['timeout'], 0)
        events = []
        while not app.events.empty():
            events.append(app.events.get_nowait())
        return events[-1]

    def test_raw_recording_and_csv(self):
        payload = frame(1, meta())+frame(2, xyz(), seq=1)
        with tempfile.TemporaryDirectory(dir=self.cache) as directory:
            event = self.run_capture(payload, Path(directory))
            self.assertEqual(event[0], 'done', event)
            self.assertEqual((event[2]/'raw.bin').read_bytes(), payload)
            self.assertTrue((event[2]/'csv'/'manifest.json').exists())
            self.assertTrue((event[2]/'csv'/'samples.csv').exists())
            report = json.loads((event[2]/'demo_report.json').read_text(encoding='utf-8'))
            self.assertTrue(report['link_passed'])
            self.assertTrue(report['quality_checks_passed'])
            self.assertEqual(report['samples'], 1)
            self.assertEqual(report['last_sample']['raw_x'], '1000')
            self.assertTrue((event[2]/'capture.json').exists())

    def test_empty_port_is_not_success(self):
        with tempfile.TemporaryDirectory(dir=self.cache) as directory:
            event = self.run_capture(b'', Path(directory))
            self.assertEqual(event[0], 'error')
            self.assertTrue((event[2]/'raw.bin').exists())
            self.assertFalse((event[2]/'csv').exists())

    def test_low_rate_recording_to_report(self):
        metadata=bytearray(meta())
        struct.pack_into('<I',metadata,4,32)
        metadata[117:120]=bytes([1,32,3])
        payload=frame(1,bytes(metadata))+frame(4,struct.pack('<hhh',1000,-1000,0),seq=1)
        with tempfile.TemporaryDirectory(dir=self.cache) as directory:
            event=self.run_capture(payload,Path(directory))
            self.assertEqual(event[0],'done',event)
            report=json.loads((event[2]/'demo_report.json').read_text(encoding='utf-8'))
            self.assertTrue(report['quality_checks_passed'])
            self.assertEqual(report['last_sample']['sample_kind'],'filtered_acceleration')

    def test_noise_is_not_success(self):
        with tempfile.TemporaryDirectory(dir=self.cache) as directory:
            event = self.run_capture(b'not sensor data'*10, Path(directory))
            self.assertEqual(event[0], 'error')
            report = json.loads((event[2]/'demo_report.json').read_text(encoding='utf-8'))
            self.assertFalse(report['link_passed'])

    def test_segments_and_corruption_are_reported(self):
        broken = bytearray(frame(2, xyz(), seq=2, sample=1, entry=1))
        broken[67] ^= 0x80
        payload = (frame(1, meta())+frame(2, xyz(), seq=1)+bytes(broken)
                   +frame(2, xyz(), seq=3, segment=1, sample=2, entry=2))
        with tempfile.TemporaryDirectory(dir=self.cache) as directory:
            event = self.run_capture(payload, Path(directory))
            report = json.loads((event[2]/'demo_report.json').read_text(encoding='utf-8'))
            self.assertTrue(report['link_passed'])
            self.assertEqual(report['bad_crc'], 1)
            self.assertFalse(report['quality_checks_passed'])
            self.assertEqual(report['continuity_segments'], 2)
            self.assertEqual(report['longest_segment_samples'], 1)
            self.assertTrue(any('电脑接收帧异常' in warning for warning in report['warnings']))


if __name__ == '__main__':
    unittest.main()
