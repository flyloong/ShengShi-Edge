"""Protocol v2 smoke/stress probe. Requires flashed RTOS firmware, port released."""
import serial,struct,zlib,time,collections,json,argparse
from pathlib import Path
MAGIC=b'\xa5\x5a\xc3\x3c'
def encode(text,seq):
 p=text.encode();h=bytes([1,1,0,0])+struct.pack('<HH',seq,len(p));return MAGIC+h+p+struct.pack('<I',zlib.crc32(h+p))
class Probe:
 def __init__(self,port,baud):
  self.s=serial.Serial();self.s.port=port;self.s.baudrate=baud;self.s.timeout=.05;self.s.dtr=False;self.s.rts=False;self.s.open();time.sleep(.2);self.buffer=bytearray();self.seq=0;self.bad=0;self.gestures=0;self.cameras=0;self.image=bytearray();self.offset=0;self.frame=None;self.last_image=b'';self.responses={};self.events=[]
 def command(self,text):
  self.seq+=1;self.s.write(encode(text,self.seq));deadline=time.monotonic()+3
  while self.seq not in self.responses and time.monotonic()<deadline:self.read()
  if self.seq not in self.responses:raise RuntimeError('Timeout '+text)
  return self.responses.pop(self.seq)
 def read(self):
  self.buffer.extend(self.s.read(max(1,self.s.in_waiting)))
  while len(self.buffer)>=12:
   n=struct.unpack_from('<H',self.buffer,10)[0]
   if self.buffer[:4]!=MAGIC or self.buffer[4]!=1 or n>600:
    del self.buffer[0];self.bad+=1;continue
   if len(self.buffer)<n+16:return
   if zlib.crc32(self.buffer[4:12+n])!=struct.unpack_from('<I',self.buffer,12+n)[0]:
    del self.buffer[0];self.bad+=1;continue
   t,ch=self.buffer[5:7];seq=struct.unpack_from('<H',self.buffer,8)[0];p=bytes(self.buffer[12:12+n]);del self.buffer[:n+16]
   if t==2:self.responses[seq]=p.decode(errors='replace').strip()
   if t==3 and ch in (3,5) and len(p)==28:self.events.append(struct.unpack('<7I',p))
   if t==3 and ch==4:self.on_pad(p)
   if t==4 and ch==1:self.gestures+=1;self.on_gesture(p)
   if t==4 and ch==2:
    frame,w,h,off,total=struct.unpack_from('<IHHII',p)
    if off==0:self.image=bytearray();self.offset=0;self.frame=frame
    if frame!=self.frame or off!=self.offset:raise RuntimeError('camera chunk loss')
    self.image.extend(p[16:]);self.offset+=len(p)-16
    if self.offset==total:self.cameras+=1;self.last_image=bytes(self.image)
 def on_pad(self,p):pass
 def on_gesture(self,p):pass
 def close(self):self.s.close()
if __name__=='__main__':
 a=argparse.ArgumentParser();a.add_argument('--port',default='COM3');a.add_argument('--baud',type=int,default=115200);a.add_argument('--seconds',type=int,default=30);args=a.parse_args();p=Probe(args.port,args.baud)
 try:
  print(p.command('ping'));print(p.command('camera off'));print(p.command('stream on'));print(p.command('status'));print(p.command('camera on'))
  end=time.monotonic()+args.seconds
  while time.monotonic()<end:p.read()
  print(p.command('camera off'));print(p.command('rtos'));print(p.command('status'))
  print(json.dumps(dict(gesture_frames=p.gestures,camera_frames=p.cameras,rejected=p.bad,camera_bytes=collections.Counter(p.last_image).most_common(8),sample=p.last_image[:64].hex())))
  Path('tmp/camera-last.rgb565').write_bytes(p.last_image)
  bad=bytearray(encode('reset',62000));bad[-1]^=1;p.s.write(bad);print('CRC recovery:',p.command('ping'));assert 62000 not in p.responses
 finally:
  try:p.command('camera off');p.command('stream off')
  finally:p.close()
