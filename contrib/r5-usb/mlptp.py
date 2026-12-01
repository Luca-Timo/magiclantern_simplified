#!/usr/bin/env python3
"""Minimal USB client for ML's CHDK PTP extension (opcode 0x9999).

  python3 tools/mlptp.py info                  # Canon PTP only: GetDeviceInfo
  python3 tools/mlptp.py version               # ML handler: CHDK Version (reply only)
  python3 tools/mlptp.py peek ADDR [LEN]       # ML handler: GetMemory, hexdump
  python3 tools/mlptp.py dump ADDR LEN FILE    # ML handler: GetMemory to a file
  python3 tools/mlptp.py test                  # info, version, then peek ROM vs roms/R5/ROM0.BIN
  python3 tools/mlptp.py dwc3                  # USB controller ID + build options (host mode?)

Needs pyusb + libusb (Homebrew). macOS's ptpcamerad grabs Canon cameras;
if the device is busy: `killall -STOP ptpcamerad` while testing,
`killall -CONT ptpcamerad` afterwards.
"""
import os, struct, sys
import usb.core, usb.util

CANON = 0x04A9
CMD, DATA, RESP = 1, 2, 3
OC_CHDK = 0x9999
CHDK_VERSION, CHDK_GETMEM = 0, 1


class PTP:
    def __init__(self):
        self.dev = usb.core.find(idVendor=CANON)
        if self.dev is None:
            sys.exit("no Canon USB device found (camera on, cable in, USB mode PC connection?)")
        try:
            if self.dev.is_kernel_driver_active(0):
                self.dev.detach_kernel_driver(0)
        except Exception:
            pass
        self.dev.set_configuration()
        intf = self.dev.get_active_configuration()[(0, 0)]
        ep = lambda d, t: usb.util.find_descriptor(intf, custom_match=lambda e:
            usb.util.endpoint_direction(e.bEndpointAddress) == d and usb.util.endpoint_type(e.bmAttributes) == t)
        self.out = ep(usb.util.ENDPOINT_OUT, usb.util.ENDPOINT_TYPE_BULK)
        self.inp = ep(usb.util.ENDPOINT_IN, usb.util.ENDPOINT_TYPE_BULK)
        self.tid = 0
        for e in (self.out, self.inp):        # a stalled earlier session leaves endpoints halted
            try: self.dev.clear_halt(e)
            except Exception: pass
        print(f"device {self.dev.idVendor:04x}:{self.dev.idProduct:04x} {usb.util.get_string(self.dev, self.dev.iProduct)}")

    def open(self, tries=4):
        """OpenSession, recovering a connection left stuck by an earlier run
        (ptpcamerad, or a script stopped mid-transfer): USB reset and retry."""
        import time
        for i in range(tries):
            try:
                rc, _, _ = self.op(0x1002, (1,), timeout=3000)
                return rc
            except usb.core.USBError as e:
                print(f"OpenSession attempt {i + 1}: {e}; resetting USB")
                try:
                    self.dev.reset()
                except Exception:
                    pass
                time.sleep(2)
                self.__init__()
        sys.exit("camera does not answer: unplug and replug the USB cable, then retry")

    def _read_container(self, timeout):
        buf = bytes(self.inp.read(512 * 1024, timeout=timeout))
        length, ctype, code, tid = struct.unpack_from('<IHHI', buf)
        while len(buf) < length:
            buf += bytes(self.inp.read(512 * 1024, timeout=timeout))
        return ctype, code, buf[12:length]

    def op(self, code, params=(), timeout=5000):
        self.tid += 1
        pkt = struct.pack('<IHHI', 12 + 4 * len(params), CMD, code, self.tid) + b''.join(struct.pack('<I', p) for p in params)
        self.out.write(pkt, timeout=timeout)
        data = b''
        while True:
            ctype, rc, payload = self._read_container(timeout)
            if ctype == DATA:
                data += payload
            elif ctype == RESP:
                n = len(payload) // 4
                return rc, struct.unpack(f'<{n}I', payload), data

    def op_data(self, code, params, data, timeout=5000):
        """Operation with a host->camera data phase."""
        self.tid += 1
        pkt = struct.pack('<IHHI', 12 + 4 * len(params), CMD, code, self.tid) + b''.join(struct.pack('<I', p) for p in params)
        self.out.write(pkt, timeout=timeout)
        self.out.write(struct.pack('<IHHI', 12 + len(data), DATA, code, self.tid) + data, timeout=timeout)
        while True:
            ctype, rc, payload = self._read_container(timeout)
            if ctype == RESP:
                n = len(payload) // 4
                return rc, struct.unpack(f'<{n}I', payload), b''


def hexdump(addr, data):
    for i in range(0, len(data), 16):
        row = data[i:i + 16]
        print(f"{addr + i:08x}  {row.hex(' '):<48}  {''.join(chr(c) if 32 <= c < 127 else '.' for c in row)}")


DWC3 = 0xDEC0C100   # Synopsys DWC3 global registers (Canon uses 0xDEC0C000 as base + 0x100..)


def dwc3(getmem):
    """Read the DWC3 ID and hardware-parameter registers. ML's GetMemory copies
    with aligned 32-bit loads, so this is a plain register read; the controller is
    clocked while the camera is connected over USB."""
    r = struct.unpack('<16I', getmem(DWC3, 0x40))       # 0xC100..0xC13C
    hw = struct.unpack('<8I', getmem(DWC3 + 0x40, 0x20))  # GHWPARAMS0..7 at 0xC140
    gsnpsid, gctl = r[8], r[4]                          # 0xC120, 0xC110
    print(f"GSNPSID  {gsnpsid:08x}  ({'DWC_usb3 ' + format(gsnpsid & 0xffff, 'x') if gsnpsid >> 16 == 0x5533 else 'DWC_usb31/32 or unknown' if gsnpsid >> 16 in (0x3331, 0x3332) else 'unexpected'})")
    print(f"GCTL     {gctl:08x}  PRTCAPDIR={(gctl >> 12) & 3} (1 host, 2 device, 3 OTG)")
    for i, v in enumerate(hw):
        print(f"GHWPARAMS{i} {v:08x}")
    mode = hw[0] & 7
    print(f"\nbuilt-in mode: {mode} = " + {0: 'DEVICE ONLY (no host mode in hardware)', 1: 'HOST ONLY',
          2: 'DUAL-ROLE: host mode exists in hardware', 3: 'HUB'}.get(mode, 'unknown'))
    rp = os.path.join(os.environ.get('R5_WORK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')), 'logs', 'dwc3_regs.txt')
    os.makedirs(os.path.dirname(rp), exist_ok=True)
    open(rp, 'w').write(' '.join(f'{x:08x}' for x in r + hw) + '\n')
    print(f"saved {rp}")


def main():
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    p = PTP()
    rc = p.open()                           # OpenSession
    print(f"OpenSession -> {rc:#x}" + ("" if rc in (0x2001, 0x201e) else "  (unexpected)"))
    if os.environ.get('REMOTE', '1') != '0':
        # Canon remote mode, as the other tools: the camera keeps its normal
        # screen / LiveView instead of switching to "connected to a computer"
        for code in (0x9114, 0x9115):
            p.op(code, (1,))

    def info():
        rc, _, data = p.op(0x1001)
        print(f"GetDeviceInfo -> {rc:#x}, {len(data)} bytes")
        ops = []
        if len(data) > 8:
            off = 8; off += 1 + 2 * data[off]  # skip vendor ext desc string
            off += 2                           # functional mode
            n = struct.unpack_from('<I', data, off)[0]; off += 4
            ops = struct.unpack_from(f'<{n}H', data, off)
        print(f"  {len(ops)} operations; 0x9999 (ML/CHDK) listed: {OC_CHDK in ops}")

    def version():
        rc, par, _ = p.op(OC_CHDK, (CHDK_VERSION,))
        print(f"CHDK Version -> {rc:#x} params {par}")
        return rc == 0x2001

    def getmem(addr, n):
        if addr < 0x10000:                  # page 0 is unmapped: reading it reboots the camera
            sys.exit(f"refusing to read {addr:#x}: below 0x10000 crashes the camera")
        rc, par, data = p.op(OC_CHDK, (CHDK_GETMEM, addr, n), timeout=20000)
        if rc != 0x2001:
            sys.exit(f"GetMemory {addr:#x}+{n:#x} -> {rc:#x}")
        return data

    cmd = a[0]
    if cmd == 'info':
        info()
    elif cmd == 'version':
        version()
    elif cmd == 'peek':
        addr = int(a[1], 16); n = int(a[2], 16) if len(a) > 2 else 0x100
        hexdump(addr, getmem(addr, n))
    elif cmd == 'dump':
        addr, n = int(a[1], 16), int(a[2], 16)
        data = getmem(addr, n)
        open(a[3], 'wb').write(data)
        print(f"wrote {len(data)} bytes to {a[3]}")
    elif cmd == 'test':
        info()
        if not version():
            sys.exit("ML handler did not answer: stop here")
        data = getmem(0xE0000000, 0x100)
        rom = os.path.join(os.environ.get('R5_WORK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')), 'roms', 'R5', 'ROM0.BIN')
        ok = os.path.exists(rom) and open(rom, 'rb').read(0x100) == data
        print(f"GetMemory 0xE0000000+0x100: {len(data)} bytes, matches ROM0.BIN: {ok}")
        hexdump(0xE0000000, data[:0x40])
    elif cmd == 'dwc3':
        dwc3(getmem)
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
