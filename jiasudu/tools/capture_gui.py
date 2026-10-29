"""Click-operated raw recording + offline conversion; no per-frame UI work."""
from datetime import datetime
import os
import json
from pathlib import Path
import queue
import sys
import threading
import time
import tkinter as tk
from tkinter import ttk, messagebox
import uuid

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE/'vendor'))
sys.path.insert(0, str(HERE))
import serial
from serial.tools import list_ports
from stream import convert
from demo_report import write_demo_report


class CaptureApp:
    def __init__(self, root):
        self.root = root
        self.running = False
        self.stop_event = threading.Event()
        self.events = queue.Queue()
        self.destination = None
        root.title('去内脏刀片振动采集 Demo')
        root.geometry('820x650')
        frame = ttk.Frame(root, padding=18)
        frame.pack(fill='both', expand=True)
        ttk.Label(frame, text='数据串口（低频 Demo：115200 baud / 8N1；输出约 833.34 Hz）').pack(anchor='w')
        row = ttk.Frame(frame)
        row.pack(fill='x', pady=8)
        self.port = ttk.Combobox(row, width=48, state='readonly')
        self.port.pack(side='left')
        self.refresh_button = ttk.Button(row, text='刷新串口', command=self.refresh)
        self.refresh_button.pack(side='left', padx=10)
        self.baudrate = ttk.Combobox(row, values=('115200','3000000'), width=10, state='readonly')
        self.baudrate.set('115200')
        self.baudrate.pack(side='left')
        ttk.Label(frame, text='实验备注（刀片编号 / 静止、空转或工作 / 工况；可选）：').pack(anchor='w')
        self.notes = ttk.Entry(frame)
        self.notes.pack(fill='x', pady=4)
        row = ttk.Frame(frame)
        row.pack(fill='x', pady=8)
        ttk.Label(row, text='录制秒数：').pack(side='left')
        self.seconds = ttk.Entry(row, width=10)
        self.seconds.insert(0, '10')
        self.seconds.pack(side='left')
        self.start_button = ttk.Button(row, text='开始录制并导出', command=self.start)
        self.start_button.pack(side='left', padx=12)
        self.stop_button = ttk.Button(row, text='停止录制', command=self.stop_event.set, state='disabled')
        self.stop_button.pack(side='left')
        self.folder_button = ttk.Button(frame, text='打开结果文件夹', command=self.open_folder, state='disabled')
        self.folder_button.pack(anchor='w', pady=8)
        self.status = tk.StringVar(value='先连接 USB TO UART，并让固件持续运行。录制时不要暂停调试。')
        ttk.Label(frame, textvariable=self.status, wraplength=675, justify='left').pack(anchor='w', pady=10)
        ttk.Label(frame, text='先存原始二进制，停止后再转 CSV。\n时间轴为各连续片段内的标称时间；不跨数据间断拼接。',
                  foreground='#555555').pack(anchor='w', pady=8)
        self.log = tk.Text(frame, height=12, wrap='word', state='disabled')
        self.log.pack(fill='both', expand=True)
        root.protocol('WM_DELETE_WINDOW', self.close)
        self.refresh()
        root.after(100, self.poll_events)

    def refresh(self):
        ports = list(list_ports.comports())
        self.ports = {f'{p.device} — {p.description}': p.device for p in ports}
        self.port['values'] = list(self.ports)
        if self.ports:
            preferred = [k for k in self.ports if any(s in k.lower() for s in ('ch340','ch341','cp210','usb'))]
            self.port.set((preferred or list(self.ports))[0])
        else:
            self.port.set('')

    def start(self):
        if self.running:
            return
        port = self.ports.get(self.port.get())
        try:
            seconds = float(self.seconds.get())
            if not 0 < seconds <= 86400:
                raise ValueError
        except ValueError:
            messagebox.showerror('录制时间', '请输入大于 0、且不超过 86400 的秒数。')
            return
        if not port:
            messagebox.showerror('选择串口', '请连接开发板 USB TO UART，刷新后选择对应 COM 口。')
            return
        self.running = True
        self.stop_event.clear()
        self.start_button['state'] = 'disabled'
        self.refresh_button['state'] = 'disabled'
        self.port['state'] = 'disabled'
        self.stop_button['state'] = 'normal'
        self.folder_button['state'] = 'disabled'
        self.status.set('正在打开串口……')
        notes = self.notes.get().strip()
        baudrate = int(self.baudrate.get())
        self.baudrate['state'] = 'disabled'
        threading.Thread(target=self.record, args=(port, seconds, notes, baudrate), daemon=True).start()

    def record(self, port, seconds, notes='', baudrate=115200):
        count = 0
        destination = None
        try:
            # Some USB-UART drivers wait for the entire requested buffer despite
            # a short read timeout. Nonblocking reads keep stop/deadline bounded.
            with serial.Serial(port, baudrate, timeout=0, bytesize=8,
                               parity='N', stopbits=1, rtscts=False, dsrdtr=False) as uart:
                # pySerial's Windows default is only 4 KiB (~20 ms of this
                # stream). Request margin for host scheduling/disk stalls.
                uart.set_buffer_size(rx_size=262144, tx_size=4096)
                self.events.put(('status', f'串口 {port} 已打开，开始接收（{baudrate:,} baud）。'))
                destination = HERE.parent/'recordings'/(datetime.now().strftime('%Y%m%d_%H%M%S')+'_'+uuid.uuid4().hex[:6])
                destination.mkdir(parents=True, exist_ok=False)
                raw = destination/'raw.bin'
                capture = dict(started_at=datetime.now().astimezone().isoformat(),
                               port=port, baudrate=baudrate, requested_seconds=seconds,
                               notes=notes, purpose='Fish evisceration blade vibration demo')
                (destination/'capture.json').write_text(json.dumps(capture, ensure_ascii=False, indent=2), encoding='utf-8')
                started = last_update = time.monotonic()
                with raw.open('xb') as out:
                    while not self.stop_event.is_set() and time.monotonic()-started < seconds:
                        chunk = uart.read(65536)
                        if chunk:
                            out.write(chunk)
                            count += len(chunk)
                        else:
                            self.stop_event.wait(0.005)
                        now = time.monotonic()
                        if now-last_update >= 0.5:
                            self.events.put(('status', f'录制中：{now-started:.1f} 秒，已保存 {count:,} 字节。'))
                            last_update = now
                capture.update(elapsed_seconds=time.monotonic()-started, received_bytes=count,
                               stopped_by_user=self.stop_event.is_set(),
                               ended_at=datetime.now().astimezone().isoformat())
                (destination/'capture.json').write_text(json.dumps(capture, ensure_ascii=False, indent=2), encoding='utf-8')
            if not count:
                raise RuntimeError('没有收到数据。确认选择的是 USB-UART 串口、固件已继续运行，且 PA9→RXD 跳线接通。')
            self.events.put(('status', f'已保存 {count:,} 字节，正在离线校验并导出 CSV，请等待……'))
            convert(raw, destination/'csv')
            acceptance, summary = write_demo_report(destination, capture)
            text = summary+f'\n结果：{destination}'
            if not acceptance['link_passed']:
                self.events.put(('error', text, destination))
                return
            self.events.put(('done', text, destination))
        except Exception as exc:
            self.events.put(('error', f'{exc}\n原始文件如已生成，将保留在：{destination}', destination))

    def poll_events(self):
        try:
            while True:
                event = self.events.get_nowait()
                self.status.set(event[1].split('\n', 1)[0])
                self.log['state'] = 'normal'
                self.log.insert('end', event[1]+'\n')
                self.log.see('end')
                self.log['state'] = 'disabled'
                if event[0] in ('done', 'error'):
                    self.running = False
                    self.destination = event[2]
                    self.start_button['state'] = 'normal'
                    self.refresh_button['state'] = 'normal'
                    self.port['state'] = 'readonly'
                    self.baudrate['state'] = 'readonly'
                    self.stop_button['state'] = 'disabled'
                    self.folder_button['state'] = 'normal' if self.destination else 'disabled'
        except queue.Empty:
            pass
        self.root.after(100, self.poll_events)

    def open_folder(self):
        if self.destination:
            os.startfile(str(self.destination))

    def close(self):
        if self.running:
            self.stop_event.set()
            self.status.set('正在停止录制或导出；完成后可关闭窗口，避免截断文件。')
        else:
            self.root.destroy()


if __name__ == '__main__':
    root = tk.Tk()
    CaptureApp(root)
    root.mainloop()
