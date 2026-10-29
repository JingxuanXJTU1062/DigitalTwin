import csv
from pathlib import Path
import struct
import tempfile
import unittest
import zlib
from stream import Decoder, HEADER, convert


def frame(kind, payload=b'', seq=0, segment=0, sample=0, entry=0):
    count = len(payload)//7 if kind == 2 else len(payload)//6 if kind == 4 else 0
    h = HEADER.pack(b'I3WB',1,kind,64,len(payload),count,seq,segment,0,
                    sample,entry,0,0,0,0,1234,0)
    data=h+payload
    return data+struct.pack('<I',zlib.crc32(data))


def meta():
    p=bytearray(120)
    struct.pack_into('<IIIHHHBBI',p,0,26667,1,25000,16,488,128,32,0x7b,0)
    struct.pack_into('<3f',p,36,1,1,1)
    p[76:108]=b'0123456789abcdef0123456789abcdef'
    return bytes(p)


def xyz(x=1000,y=-1000,z=0):
    return b'\x10'+struct.pack('<hhh',x,y,z)


def ts(t):
    return b'\x20'+struct.pack('<I',t)+b'\0\0'


class StreamTests(unittest.TestCase):
    def test_filtered_rate_units_and_gap(self):
        filtered_meta=bytearray(meta())
        struct.pack_into('<I',filtered_meta,4,32)
        filtered_meta[117:120]=bytes([1,32,3])
        payload=struct.pack('<hhhhhh',1000,-1000,0,2000,-2000,100)
        source=(frame(1,bytes(filtered_meta))+
                frame(4,payload,seq=1)+
                frame(4,payload[:6],seq=3,segment=1,sample=4,entry=4))
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp); (root/'raw.bin').write_bytes(source)
            report=convert(root/'raw.bin',root/'csv')
            with (root/'csv/samples.csv').open() as f:
                rows=list(csv.DictReader(f))
            self.assertEqual(report['samples'],3)
            self.assertEqual(rows[0]['sample_kind'],'filtered_acceleration')
            self.assertAlmostEqual(float(rows[1]['t_segment_est_s']),32/26667,places=9)
            self.assertEqual(float(rows[2]['t_segment_est_s']),0)
            self.assertAlmostEqual(float(rows[0]['ax_m_s2']),4.7856452)
            self.assertEqual(rows[0]['tag'],'')
            self.assertEqual(report['sessions'][0]['decimation_factor'],32)

    def test_byte_at_time_and_concatenated(self):
        source=b'noise'+frame(1,meta())+frame(2,xyz(),seq=1)
        decoder=Decoder()
        result=[]
        for b in source:
            result.extend(decoder.feed(bytes([b])))
        self.assertEqual([x['kind'] for x in result],[1,2])
        self.assertEqual(decoder.skipped_bytes,5)

    def test_crc_corruption_resync_and_truncated_tail(self):
        broken=bytearray(frame(2,xyz(),seq=1)); broken[67]^=0x80
        decoder=Decoder()
        frames=list(decoder.feed(bytes(broken)+frame(3,seq=2)+frame(3,seq=3)[:-2]))
        self.assertEqual([x['seq'] for x in frames],[2])
        self.assertEqual(decoder.bad_crc,1)
        self.assertGreater(len(decoder.buffer),0)

    def test_reject_false_magic_length(self):
        false=bytearray(frame(3)); struct.pack_into('<H',false,8,65535)
        decoder=Decoder()
        self.assertEqual(len(list(decoder.feed(false+frame(3,seq=5)))),1)

    def test_units_gap_reboot_and_timestamp_wrap(self):
        source=(frame(1,meta())+
                frame(2,xyz()+ts(0xfffffff0)+xyz()+ts(0x10),seq=1)+
                frame(2,xyz(),seq=3,segment=1,sample=100,entry=200)+
                frame(1,meta(),seq=0)+frame(2,xyz(),seq=1))
        with tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parents[1]) as tmp:
            root=Path(tmp); (root/'raw.bin').write_bytes(source)
            report=convert(root/'raw.bin',root/'csv')
            with (root/'csv/samples.csv').open() as f:
                rows=list(csv.DictReader(f))
            with (root/'csv/timestamp_anchors.csv').open() as f:
                anchors=list(csv.DictReader(f))
            self.assertEqual(report['samples'],4)
            self.assertEqual(len(report['sessions']),2)
            self.assertAlmostEqual(float(rows[0]['ax_m_s2']),4.7856452)
            self.assertAlmostEqual(float(rows[1]['t_segment_est_s']),1/26667,places=9)
            self.assertEqual(float(rows[2]['t_segment_est_s']),0)
            self.assertEqual(rows[3]['session'],'1')
            self.assertEqual(int(anchors[1]['sensor_ticks_unwrapped']),0x100000010)

    def test_midstream_waits_for_units(self):
        with tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parents[1]) as tmp:
            root=Path(tmp)
            (root/'raw.bin').write_bytes(frame(2,xyz())+frame(1,meta(),seq=1)+
                                        frame(2,xyz(),seq=2,sample=1,entry=1))
            result=convert(root/'raw.bin',root/'csv')
            self.assertEqual(result['samples'],1)

    def test_runtime_sensor_fault_retains_prior_data(self):
        failed=bytearray(meta())
        struct.pack_into('<i',failed,108,-5)
        with tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parents[1]) as tmp:
            root=Path(tmp)
            (root/'raw.bin').write_bytes(frame(1,meta())+frame(2,xyz(),seq=1)+
                                        frame(1,bytes(failed),seq=2,segment=1))
            result=convert(root/'raw.bin',root/'csv')
            self.assertEqual(result['samples'],1)
            self.assertEqual(result['sessions'][0]['sensor_status'],-5)


if __name__=='__main__':
    unittest.main()
