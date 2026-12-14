"""Local serial heatmap viewer. python monitor.py --list / --port COM5 / --demo."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import queue
import threading
import time
from gesture_protocol import Decoder

state = {'connected':False, 'frame':None, 'last_event':'none', 'response':'', 'error':''}
lock = threading.Lock()
commands = queue.Queue(maxsize=16)
stop = threading.Event()

def command_allowed(cmd):
    words=cmd.split()
    if cmd in ('status','poll','forcecal','reset','mode dynamic','mode tracking','mode linger','flip 0','flip 1'):
        return True
    if len(words)==3 and words[0]=='regions' and all(w.isdigit() for w in words[1:]):
        return 1<=int(words[1])<=10 and 1<=int(words[2])<=6
    if len(words)==2 and words[0]=='gear' and words[1].isdigit():
        return 0<=int(words[1])<=100
    return False

def reader(port):
    import serial
    try:
        with serial.Serial(port,115200,timeout=0.02,write_timeout=0.5) as ser:
            ser.write(b'stream off\n'); time.sleep(.2); ser.reset_input_buffer()
            ser.write(b'events off\n'); time.sleep(.1); ser.reset_input_buffer()
            ser.write(b'stream on\n')
            decoder=Decoder()
            with lock: state['connected']=True
            start=time.monotonic(); count=0
            while not stop.is_set():
                try: cmd=commands.get_nowait()
                except queue.Empty: cmd=None
                if cmd:
                    ser.write(b'stream off\n'); time.sleep(.2); ser.reset_input_buffer()
                    ser.write((cmd+'\n').encode('ascii')); time.sleep(.25)
                    response=ser.read(ser.in_waiting).decode('ascii',errors='replace')
                    with lock: state['response']=response.strip()
                    ser.write(b'stream on\n'); decoder=Decoder()
                for frame in decoder.feed(ser.read(ser.in_waiting or 1)):
                    count+=1
                    with lock:
                        state['frame']=frame
                        state['fps']=round(count/max(.01,time.monotonic()-start),1)
                        state['updated']=time.time()
                        if frame['gesture']!='none': state['last_event']=frame['gesture']
            ser.write(b'stream off\n')
    except Exception as exc:
        with lock: state['error']=str(exc)
    finally:
        with lock: state['connected']=False

class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def send(self,content,kind='application/json',code=200):
        self.send_response(code); self.send_header('Content-Type',kind)
        self.send_header('Cache-Control','no-store'); self.end_headers(); self.wfile.write(content)
    def do_GET(self):
        if self.path=='/': self.send(Path(__file__).with_name('monitor.html').read_bytes(),'text/html; charset=utf-8')
        elif self.path=='/api':
            with lock: payload=json.dumps(state).encode()
            self.send(payload)
        else: self.send(b'{}',code=404)
    def do_POST(self):
        # Browser commands are restricted to this local page and a short allowlist.
        if self.path!='/command' or self.headers.get('Origin')!=f'http://{self.headers.get("Host")}':
            self.send(b'{}',code=403); return
        try:
            size=int(self.headers.get('Content-Length','0'))
            if not 0<size<256: raise ValueError()
            cmd=json.loads(self.rfile.read(size))['command']
            if not command_allowed(cmd): raise ValueError()
            commands.put_nowait(cmd)
            self.send(b'{"queued":true}')
        except (ValueError, KeyError, TypeError, queue.Full): self.send(b'{}',code=400)

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--list',action='store_true'); parser.add_argument('--port')
    parser.add_argument('--http-port',type=int,default=8765); parser.add_argument('--demo',action='store_true')
    args=parser.parse_args()
    if args.list:
        from serial.tools.list_ports import comports
        for p in comports(): print(p.device, p.description)
        return
    if not args.port and not args.demo: parser.error('use --port COMx, --list or --demo')
    worker=None
    if args.demo:
        state.update(connected=False,response='DEMO: synthetic pixels, no hardware connected',
            frame=dict(pixels=[i*40 for i in range(60)],sequence=0,x=0,y=0,rotation=0,
                       state=0,maxpixel=2360,region_x=-1,region_y=-1,linger_ms=0))
    else:
        worker=threading.Thread(target=reader,args=(args.port,),daemon=True); worker.start()
    server=ThreadingHTTPServer(('127.0.0.1',args.http_port),Handler)
    print(f'Open http://127.0.0.1:{args.http_port} in your browser. Ctrl+C to stop.',flush=True)
    try: server.serve_forever()
    except KeyboardInterrupt: pass
    finally:
        stop.set(); server.server_close()
        if worker: worker.join(timeout=2)

if __name__=='__main__': main()
