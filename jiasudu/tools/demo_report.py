"""Offline demo acceptance report; never runs in the acquisition loop."""
import csv
import json
from pathlib import Path


def write_demo_report(destination, capture):
    destination = Path(destination)
    folder = destination/'csv'
    manifest = json.loads((folder/'manifest.json').read_text(encoding='utf-8'))
    first = last = None
    segment_count = longest = current = 0
    previous = None
    sample_count = 0
    with (folder/'samples.csv').open(newline='', encoding='utf-8') as source:
        for row in csv.DictReader(source):
            key = (row['session'], row['continuity'])
            if key != previous:
                segment_count += 1
                current = 0
                previous = key
            current += 1
            longest = max(longest, current)
            first = row if first is None else first
            last = row
            sample_count += 1
    maxima = dict(dropped=0, overruns=0, spi_errors=0, uart_errors=0)
    flags = 0
    sensor_fault = False
    with (folder/'events.jsonl').open(encoding='utf-8') as source:
        for line in source:
            event = json.loads(line)
            flags |= event.get('flags', 0)
            sensor_fault |= bool(event.get('metadata', {}).get('sensor_status', 0))
            for key in maxima:
                maxima[key] = max(maxima[key], event.get(key, 0))
    sessions = manifest['sessions']
    link_passed = (sample_count > 0 and bool(sessions)
                   and all(s['who_am_i'] == 0x7b for s in sessions))
    quality_passed = (link_passed and not flags and not any(maxima.values())
                      and not sensor_fault and not manifest['bad_crc']
                      and not manifest['frame_sequence_discontinuities']
                      and segment_count == 1)
    warnings = []
    if any(s.get('diagnostic_no_fifo_tx') for s in sessions):
        warnings.append('当前是仅采集诊断固件，主动关闭 XYZ 帧发送；请通过调试变量检查 FIFO，本模式不用于录制 CSV。')
    if any(s.get('filter_id') for s in sessions):
        warnings.append('当前为低通滤波后约 833.34 Hz 数据，优先分析 0–100 Hz；raw_x/y/z 是滤波后的整数值，不是传感器原始采样。时间戳锚点文件不含此模式的逐点硬件时间。')
    if flags or any(maxima.values()) or sensor_fault:
        warnings.append('发现设备异常或间断标记；按连续片段使用数据，不跨缺口拼接。')
    if manifest['bad_crc'] or manifest['frame_sequence_discontinuities']:
        warnings.append('发现电脑接收帧异常；检查接线、串口模块和接收负载。')
    if manifest['skipped_bytes'] or manifest['trailing_bytes']:
        warnings.append('有跳过字节或尾部残帧；中途开始/停止也可能产生，详见 manifest.json。')
    if any(s['calibration_id'] == 0 for s in sessions):
        warnings.append('使用标称灵敏度，尚未实测标定。')
    if sensor_fault or flags & 64:
        warnings.append('发现传感器故障，需排查后重新采集。')
        for status in sorted({s['sensor_status'] for s in sessions if s['sensor_status']}):
            detail={-1:'SPI 访问失败',-2:'启动身份检查失败',-3:'软复位超时',-4:'配置回读不一致',-5:'FIFO 恢复失败，采集已停止',-6:'FIFO 时钟下身份检查失败'}.get(status,'未知传感器错误')
            warnings.append(f'传感器错误码 {status}：{detail}。重新烧录/复位后需确认是否重现。')
    report = dict(capture=capture, link_passed=link_passed,
                  quality_checks_passed=quality_passed,
                  acceptance_scope='Received protocol-valid XYZ samples with IIS3DWB identity; not a zero-loss or lifetime-model certification.',
                  samples=sample_count, continuity_segments=segment_count,
                  longest_segment_samples=longest,
                  first_sample=first, last_sample=last,
                  device_flags_observed=flags, sensor_fault_observed=sensor_fault or bool(flags & 64),
                  device_counter_maxima=maxima,
                  counter_policy='Maximum observed cumulative counter per field, not total lost samples; counters may reset and unknown-duration gaps are not counted.',
                  bad_crc=manifest['bad_crc'],
                  frame_sequence_discontinuities=manifest['frame_sequence_discontinuities'],
                  warnings=warnings)
    lines = ['链路验收：'+('已收到有效三轴数据' if link_passed else '未通过，未收到可确认的三轴数据'),
             '连续数据检查：'+('未检测到上述帧或设备异常（不等于已证明零丢样）' if quality_passed else '未通过，不能作为已验收的连续记录'),
             f'有效三轴样本：{sample_count:,}；连续片段：{segment_count}；最长片段：{longest:,} 点',
             f'CRC 错帧：{manifest["bad_crc"]}；帧序号间断：{manifest["frame_sequence_discontinuities"]}',
             f'设备标记：0x{flags:02X}；累计计数观测最大值：{maxima}']
    if last:
        lines.append('末个有效样本（m/s²）：X={ax_m_s2}，Y={ay_m_s2}，Z={az_m_s2}'.format(**last))
    lines.extend(warnings)
    lines.append('本结果仅验证数据接收与导出；不表示零丢样，也不表示已具备刀片寿命预测能力。')
    text = '\n'.join(lines)
    (destination/'demo_report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    (destination/'demo_report.txt').write_text(text+'\n', encoding='utf-8')
    return report, text
