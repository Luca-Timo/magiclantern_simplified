#!/usr/bin/env python3
"""Button panel for the R5 2.1.0 emulator.

  docker/panel_run.sh dist/R5_210_dx_v20_qemu/magiclantern.zip     # starts qemu (VNC + input port)
  python3 tools/qemu_panel.py [--port 8765] [--qemu 127.0.0.1:4445]
  open http://localhost:8765         and the screen: vnc://localhost:5900

The page has the R5's controls; clicks (or keyboard shortcuts) become GUI events
that ML posts inside the emulator through Canon's own GUI_PostButton
(platform/R5.210/r5_qpanel.c), exactly where Canon's button handlers post them.
Event codes: R5 2.1.0 ROM (2026-12-01), see platform/R5.210/gui.h.
Half / full shutter are not GUI events on the R5 (CameraConductor only): absent.
Canon's own screens (menus, playback) are drawn by the Zico HLE (docker/gdb/hle_zico.py,
fonts from tools/zico/extract_fonts.py) and shown with ML's on the VNC screen.
"""
import argparse, http.server, json, socket, threading, time, urllib.parse

# name: (press code, release code or None, label, key)
BUTTONS = {
    'menu':   (0x0c, 0x0d, 'MENU', 'm'),
    'info':   (0x0e, 0x0f, 'INFO', 'i'),
    'play':   (0x12, 0x13, 'PLAY', 'p'),
    'trash':  (0x14, 0x15, 'Trash (ML menu)', 'Delete'),
    'q':      (0x2b, 0x2c, 'Q', 'q'),
    'set':    (0x0a, 0x0b, 'SET', 'Enter'),
    'up':     (0x77, 0x76, '▲', 'ArrowUp'),
    'down':   (0x7e, 0x76, '▼', 'ArrowDown'),
    'left':   (0x7b, 0x76, '◀', 'ArrowLeft'),
    'right':  (0x7a, 0x76, '▶', 'ArrowRight'),
    'center': (0x7f, 0x76, '●', 'c'),
    'dial_l': (0x08, None, 'Main dial ↶', '['),
    'dial_r': (0x09, None, 'Main dial ↷', ']'),
    'qdial_l': (0x00, None, 'Rear dial ↶', ','),
    'qdial_r': (0x01, None, 'Rear dial ↷', '.'),
    'tdial_l': (0x04, None, 'Top dial ↶', ';'),
    'tdial_r': (0x05, None, "Top dial ↷", "'"),
    'ael':    (0x48, 0x49, '✱ AE lock', '8'),
    'afsel':  (0x4a, 0x4b, 'AF point', 'a'),
    'afon':   (0x46, 0x47, 'AF-ON (guess)', 'f'),
    'mfn':    (0x22, 0x23, 'M-Fn', 'n'),
    'mode':   (0x44, 0x45, 'MODE', 'o'),
    'zoom':   (0x1c, 0x1d, 'Magnify', 'z'),
    'movie':  (0x2d, 0x2e, 'Movie REC', 'r'),
    'ml_open':  (0x100, None, 'ML menu open', 'F1'),
    'ml_close': (0x101, None, 'ML menu close', 'F2'),
}

PAGE = """<!doctype html><html><head><meta charset="utf-8"><title>R5 emulator panel</title>
<style>
 body{font:14px -apple-system,Segoe UI,sans-serif;background:#1d1f21;color:#ddd;margin:20px}
 h1{font-size:18px;margin:0 0 4px} .sub{color:#999;margin-bottom:16px}
 .grid{display:grid;grid-template-columns:repeat(6,auto);gap:8px;justify-content:start;margin-bottom:16px}
 button{background:#2d3136;color:#eee;border:1px solid #4a4f55;border-radius:8px;padding:10px 12px;min-width:92px;cursor:pointer}
 button:hover{background:#3a3f45} button.hit{background:#3b6ea8}
 .pad{display:grid;grid-template-columns:repeat(3,56px);gap:6px;margin:8px 0 16px}
 .pad button{min-width:0;padding:12px 0} kbd{color:#aaa;font-size:11px;display:block}
 #log{font:12px ui-monospace,monospace;color:#9c9;white-space:pre;max-height:180px;overflow:auto;background:#151617;padding:8px;border-radius:6px}
</style></head><body>
<h1>Canon EOS R5 (2.1.0) emulator</h1>
<div class="sub">Screen: VNC viewer on <b>vnc://localhost:5900</b>. Keys work while this page has focus.</div>
<div class="grid" id="main"></div>
<div class="pad" id="pad"></div>
<div class="grid" id="dials"></div>
<div id="log"></div>
<script>
const B = __BUTTONS__;
const groups = {pad:['', 'up', '', 'left','center','right', '', 'down', ''],
  dials:['dial_l','dial_r','qdial_l','qdial_r','tdial_l','tdial_r'],
  main:['menu','info','q','play','trash','set','ael','afsel','afon','mfn','mode','zoom','movie','ml_open','ml_close']};
function mk(id){ if(!id){return document.createElement('span');} const b=document.createElement('button');
  b.id='b_'+id; b.innerHTML=B[id][2]+'<kbd>'+B[id][3]+'</kbd>'; b.onclick=()=>press(id); return b; }
for (const g in groups) groups[g].forEach(id=>document.getElementById(g).appendChild(mk(id)));
function log(t){const l=document.getElementById('log'); l.textContent=t+'\\n'+l.textContent;}
async function press(id){ const b=document.getElementById('b_'+id); b&&b.classList.add('hit');
  try{ const r=await fetch('/press?b='+id); log(id+': '+await r.text()); }catch(e){ log(id+': '+e); }
  setTimeout(()=>b&&b.classList.remove('hit'),150); }
document.addEventListener('keydown',e=>{ for(const id in B){ if(B[id][3]===e.key){ e.preventDefault(); press(id); return; } } });
</script></body></html>"""


class Qemu:
    def __init__(self, addr):
        self.addr, self.sock, self.lock = addr, None, threading.Lock()

    def send(self, line):
        with self.lock:
            for attempt in range(2):
                try:
                    if not self.sock:
                        host, port = self.addr.rsplit(':', 1)
                        self.sock = socket.create_connection((host, int(port)), timeout=2)
                    self.sock.sendall((line + '\n').encode())
                    return True
                except OSError:
                    self.sock = None
            return False


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--port', type=int, default=8765)
    ap.add_argument('--qemu', default='127.0.0.1:4445')
    args = ap.parse_args()
    qemu = Qemu(args.qemu)
    page = PAGE.replace('__BUTTONS__', json.dumps(BUTTONS))

    class H(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def reply(self, code, body, ctype='text/plain'):
            data = body.encode()
            self.send_response(code)
            self.send_header('Content-Type', ctype + '; charset=utf-8')
            self.send_header('Content-Length', str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def do_GET(self):
            u = urllib.parse.urlparse(self.path)
            if u.path == '/':
                return self.reply(200, page, 'text/html')
            if u.path == '/press':
                name = urllib.parse.parse_qs(u.query).get('b', [''])[0]
                if name not in BUTTONS:
                    return self.reply(400, 'unknown button')
                press, release, label, _ = BUTTONS[name]
                ok = qemu.send(f'{press:x} 1')
                if ok and release is not None:
                    time.sleep(0.12)
                    ok = qemu.send(f'{release:x} 1')
                msg = (f'sent 0x{press:02x}' + (f' / 0x{release:02x}' if release is not None else '')) if ok \
                    else f'emulator not reachable on {args.qemu} (docker/panel_run.sh running?)'
                return self.reply(200 if ok else 503, msg)
            self.reply(404, 'not found')

    srv = http.server.ThreadingHTTPServer(('127.0.0.1', args.port), H)
    print(f"panel: http://localhost:{args.port}   (emulator input {args.qemu}, screen vnc://localhost:5900)")
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
