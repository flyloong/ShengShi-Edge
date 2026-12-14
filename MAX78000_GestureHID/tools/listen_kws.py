"""Read keyword events only; never records raw microphone audio. Framed mode required."""
import time,argparse
from probe_v2 import Probe
names='UP DOWN LEFT RIGHT STOP GO YES NO ON OFF ONE TWO THREE FOUR FIVE SIX SEVEN EIGHT NINE ZERO Unknown'.split()
a=argparse.ArgumentParser();a.add_argument('--port',default='COM3');a.add_argument('--seconds',type=int,default=60);args=a.parse_args()
p=Probe(args.port,115200)
try:
 print(p.command('camera off'),flush=True);print(p.command('stream off'),flush=True);print(p.command('kws on'),flush=True)
 print('LISTENING',p.command('kws status'),flush=True)
 end=time.monotonic()+args.seconds
 while time.monotonic()<end:
  p.read()
  while p.events:
   seq,tick,cls,confidence,raw,us,flags=p.events.pop(0)
   print(time.strftime('%H:%M:%S'), 'TEST' if flags&1 else 'MIC',names[cls],f'{confidence/100:.2f}%', 'raw='+names[raw],f'inference_us={us}',f'seq={seq}',flush=True)
 print(p.command('kws status'),flush=True);print(p.command('status'),flush=True);print('rejected',p.bad,flush=True)
finally:p.close()
