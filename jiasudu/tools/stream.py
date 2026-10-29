"""Loss-aware IIS3DWB recording decoder; standard library only for offline use."""
from __future__ import annotations
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
import struct
import sys
import time
import zlib

MAGIC = b'I3WB'
HEADER = struct.Struct('<4sBBHHHIIIQQIIIIII')
assert HEADER.size == 64


class Decoder:
    def __init__(self):
        self.buffer = bytearray()
        self.bad_crc = 0
        self.skipped_bytes = 0

    def feed(self, chunk):
        self.buffer.extend(chunk)
        while len(self.buffer) >= 64:
            pos = self.buffer.find(MAGIC)
            if pos < 0:
                self.skipped_bytes += len(self.buffer)-3
                del self.buffer[:-3]
                break
            if pos:
                self.skipped_bytes += pos
                del self.buffer[:pos]
            if len(self.buffer) < 64:
                break
            h = HEADER.unpack_from(self.buffer)
            _, version, kind, hlen, length, count, seq, segment, flags, sample, entry, drop, ovr, spi, uart, tick, _ = h
            valid = version == 1 and hlen == 64 and (
                (kind == 1 and length == 120 and count == 0) or
                (kind == 2 and 0 < count <= 128 and length == count*7) or
                (kind == 4 and 0 < count <= 32 and length == count*6) or
                (kind == 3 and length == 0 and count == 0))
            if not valid:
                self.skipped_bytes += 1
                del self.buffer[0]
                continue
            size = 64+length+4
            if len(self.buffer) < size:
                break
            if zlib.crc32(self.buffer[:size-4]) != struct.unpack_from('<I', self.buffer, size-4)[0]:
                self.bad_crc += 1
                self.skipped_bytes += 1
                del self.buffer[0]
                continue
            payload = bytes(self.buffer[64:size-4])
            del self.buffer[:size]
            yield dict(kind=kind, seq=seq, segment=segment, flags=flags,
                       sample=sample, entry=entry, dropped=drop, overruns=ovr,
                       spi_errors=spi, uart_errors=uart, read_tick_ms=tick,
                       count=count, payload=payload)


def metadata(p):
    odr_num, odr_den, tick_ns, fs, sensitivity, watermark, dec, who, cal = struct.unpack_from('<IIIHHHBBI', p)
    bias = list(struct.unpack_from('<3f', p, 24))
    gain = list(struct.unpack_from('<3f', p, 36))
    if not odr_num or not odr_den or tick_ns != 25000 or fs not in (2, 4, 8, 16):
        raise ValueError('Invalid acquisition metadata')
    if sensitivity != {2: 61, 4: 122, 8: 244, 16: 488}[fs] or dec != 32:
        raise ValueError('Unexpected sensitivity / timestamp configuration')
    if not all(math.isfinite(v) for v in bias+gain):
        raise ValueError('Non-finite calibration')
    filter_id, factor, order = p[117:120]
    if filter_id not in (0,1) or (filter_id == 1 and (factor != 32 or order != 3)):
        raise ValueError('Unsupported output filter')
    if filter_id == 1 and (odr_num != 26667 or odr_den != 32):
        raise ValueError('Unexpected filtered output rate')
    return dict(odr_num=odr_num, odr_den=odr_den, timestamp_tick_ns=tick_ns,
                full_scale_g=fs, sensitivity_ug_lsb=sensitivity,
                watermark=watermark, timestamp_decimation=dec, who_am_i=who,
                calibration_id=cal, bias_raw_lsb=bias, gain=gain,
                mcu_uid=p[48:60].hex(), registers_07_to_16=p[60:76].hex(),
                build_id=p[76:108].decode('ascii'),
                sensor_status=struct.unpack_from('<i', p, 108)[0],
                internal_freq_fine=struct.unpack_from('<b', p, 112)[0],
                registers_17_19_18=p[113:116].hex(),
                diagnostic_no_fifo_tx=p[116], filter_id=filter_id,
                output_kind='filtered_acceleration' if filter_id else 'raw_fifo',
                decimation_factor=factor if filter_id else 1,
                filter_description='CIC3 R32; 3 cascaded length-32 boxcars; gain normalized; first 3 outputs discarded after each gap' if filter_id else 'none',
                filter_group_delay_s=46.5/26667 if filter_id else 0,
                recommended_analysis_band_hz=[0,100] if filter_id else None)


def convert(source: Path, destination: Path):
    # Refuse existing output folders so a previous recording is never overwritten.
    destination.mkdir(parents=True, exist_ok=False)
    decoder = Decoder()
    session = -1
    meta = None
    last_seq = None
    expected_sample = expected_entry = None
    firmware_segment = None
    continuity = -1
    origin = 0
    samples = 0
    missing_frames = 0
    timestamp_last = None
    timestamp_wrap = 0
    digest = hashlib.sha256()
    sessions = []
    with (destination/'samples.csv').open('w', newline='', encoding='utf-8') as out, \
         (destination/'timestamp_anchors.csv').open('w', newline='', encoding='utf-8') as anchors, \
         (destination/'events.jsonl').open('w', encoding='utf-8') as events:
        w = csv.writer(out)
        w.writerow(['session','continuity','firmware_segment','sample_seq','entry_seq',
                    't_segment_est_s','time_basis','raw_x','raw_y','raw_z',
                    'ax_m_s2','ay_m_s2','az_m_s2','tag','flags','read_tick_ms','sample_kind'])
        a = csv.writer(anchors)
        a.writerow(['session','continuity','firmware_segment','entry_seq','next_sample_seq',
                    'tag','sensor_ticks_u32','sensor_ticks_unwrapped','sensor_time_est_s'])
        with source.open('rb') as raw:
            while chunk := raw.read(65536):
                digest.update(chunk)
                for frame in decoder.feed(chunk):
                    kind = frame['kind']
                    # Reboot gives frame sequence 0 plus metadata. A backward sequence
                    # otherwise also opens a new session conservatively.
                    reboot = last_seq is not None and frame['seq'] < last_seq and not (
                        last_seq > 0xffff0000 and frame['seq'] < 0x10000)
                    if reboot:
                        meta = None
                        expected_sample = expected_entry = firmware_segment = None
                        timestamp_last = None
                        timestamp_wrap = 0
                    lost = last_seq is not None and ((frame['seq']-last_seq) & 0xffffffff) != 1
                    if lost:
                        missing_frames += 1
                    last_seq = frame['seq']
                    event = {k:v for k,v in frame.items() if k != 'payload'}
                    event.update(frame_sequence_gap=lost, reboot=reboot)
                    if kind == 1:
                        new_meta = metadata(frame['payload'])
                        if meta is None:
                            session += 1
                            meta = new_meta
                            sessions.append(dict(session=session, **meta))
                        elif meta != new_meta:
                            # Runtime recovery may fail after successful start; its
                            # status is an event, not a new unit/calibration scheme.
                            old_config={k:v for k,v in meta.items() if k!='sensor_status'}
                            new_config={k:v for k,v in new_meta.items() if k!='sensor_status'}
                            if old_config != new_config:
                                raise ValueError('Configuration changed without reboot; split recording before conversion')
                            meta=new_meta
                            sessions[-1]['sensor_status']=meta['sensor_status']
                        event['metadata'] = meta
                    if kind in (2,4):
                        if meta is None:
                            # Mid-stream recording before periodic metadata: retain raw
                            # bytes, report skipped data, never guess units.
                            event['reason'] = 'waiting_for_metadata'
                        else:
                            if (kind == 4) != bool(meta['filter_id']):
                                raise ValueError('Frame kind does not match metadata filter')
                            broken = (firmware_segment != frame['segment'] or
                                      expected_sample != frame['sample'] or
                                      expected_entry != frame['entry'])
                            if broken:
                                continuity += 1
                                origin = frame['sample']
                                # Timestamp unwrap is valid only within known continuity.
                                timestamp_last = None
                                timestamp_wrap = 0
                            firmware_segment = frame['segment']
                            sample = frame['sample']
                            for i in range(frame['count']):
                                tag = frame['payload'][7*i] if kind == 2 else ''
                                p = frame['payload'][7*i+1:7*i+7] if kind == 2 else frame['payload'][6*i:6*i+6]
                                sensor = tag >> 3 if kind == 2 else 2
                                entry = frame['entry']+i
                                if sensor == 2:
                                    xyz = struct.unpack('<hhh', p)
                                    accel = [(v-b)*g*meta['sensitivity_ug_lsb']*9.80665e-6
                                             for v,b,g in zip(xyz,meta['bias_raw_lsb'],meta['gain'])]
                                    t = (sample-origin)*meta['odr_den']/meta['odr_num']
                                    w.writerow([session,continuity,firmware_segment,sample,entry,
                                                f'{t:.9f}','nominal_odr_segment_relative',*xyz,
                                                *[f'{x:.9f}' for x in accel],tag,frame['flags'],frame['read_tick_ms'],meta['output_kind']])
                                    sample += 1
                                    samples += 1
                                elif sensor == 4:
                                    ts = struct.unpack_from('<I', p)[0]
                                    if timestamp_last is not None and ts < timestamp_last:
                                        # Only large backward jumps are treated as wrapping.
                                        if timestamp_last-ts > 0x80000000:
                                            timestamp_wrap += 1 << 32
                                        else:
                                            raise ValueError('Unexpected backwards sensor timestamp')
                                    timestamp_last = ts
                                    unwrapped = ts+timestamp_wrap
                                    a.writerow([session,continuity,firmware_segment,entry,sample,
                                                tag,ts,unwrapped,f"{unwrapped*meta['timestamp_tick_ns']*1e-9:.9f}"])
                                else:
                                    raise ValueError(f'Unsupported FIFO tag {tag:#x}')
                            expected_sample = sample
                            expected_entry = frame['entry']+frame['count']
                            event['continuity_break'] = broken
                    events.write(json.dumps(event,ensure_ascii=False)+'\n')
    report = dict(source=str(source),sha256=digest.hexdigest(),samples=samples,
                  bad_crc=decoder.bad_crc,skipped_bytes=decoder.skipped_bytes,
                  trailing_bytes=len(decoder.buffer),frame_sequence_discontinuities=missing_frames,
                  sessions=sessions,
                  time_policy='Nominal ODR within each contiguous segment; no absolute wall time; '
                  'FIFO read time is diagnostic only; raw timestamp anchors retained separately; '
                  'no assumed exact timestamp-to-XYZ association or gap duration.')
    (destination/'manifest.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
    return report


def capture(port, output, seconds, baudrate=115200):
    import serial  # Optional: pip install -r tools/requirements.txt
    started = time.monotonic()
    count = 0
    # Raw recording has priority: no parsing, CSV or console formatting per frame.
    with open(output,'xb') as out, serial.Serial(port,baudrate,timeout=0) as uart:
        uart.set_buffer_size(rx_size=262144,tx_size=4096)
        try:
            while seconds <= 0 or time.monotonic()-started < seconds:
                chunk = uart.read(65536)
                if chunk:
                    out.write(chunk)
                    count += len(chunk)
                else:
                    time.sleep(0.005)
        except KeyboardInterrupt:
            pass
    print(f'Recorded {count} bytes to {output}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='command',required=True)
    c = sub.add_parser('capture')
    c.add_argument('--port',required=True)
    c.add_argument('--output',type=Path,required=True)
    c.add_argument('--seconds',type=float,default=0)
    c.add_argument('--baudrate',type=int,default=115200)
    d = sub.add_parser('decode')
    d.add_argument('input',type=Path)
    d.add_argument('destination',type=Path)
    args = parser.parse_args()
    if args.command == 'capture':
        capture(args.port,args.output,args.seconds,args.baudrate)
    else:
        print(json.dumps(convert(args.input,args.destination),ensure_ascii=False,indent=2))


if __name__ == '__main__':
    main()
