"""Decoder for the EVKIT 40-byte header and 60 signed big-endian pixels."""
import math
import struct

EVENTS = ('none', 'click', 'rotate_cw', 'rotate_ccw', 'swipe_left', 'swipe_right',
          'swipe_up', 'swipe_down', 'reserved', 'wave', 'linger_to_click',
          'sensor_overrange', 'error', 'double_click')

class Decoder:
    def __init__(self):
        self.buffer = bytearray()

    def feed(self, data):
        self.buffer.extend(data)
        frames = []
        while len(self.buffer) >= 160:
            start = self.buffer.find(b'\xff\xff')
            if start < 0:
                self.buffer[:] = self.buffer[-1:]
                break
            del self.buffer[:start]
            if len(self.buffer) < 160:
                break
            b = self.buffer
            x, y = struct.unpack_from('<f', b, 10)[0], struct.unpack_from('<f', b, 15)[0]
            rotation, dx, dy = struct.unpack_from('<fff', b, 20)
            if b[2] >= len(EVENTS) or b[3] > 2 or not all(map(math.isfinite, (x,y,rotation,dx,dy))):
                del b[0]
                continue
            frames.append(dict(gesture=EVENTS[b[2]], state=b[3], maxpixel=struct.unpack_from('>h',b,6)[0],
                x=x, y=y, rotation=rotation, dx=dx, dy=dy,
                region_x=b[14] if b[14]!=255 else -1, region_y=b[19] if b[19]!=255 else -1,
                linger_ms=struct.unpack_from('<I',b,32)[0], sequence=struct.unpack_from('<I',b,36)[0],
                pixels=list(struct.unpack_from('>60h',b,40))))
            del b[:160]
        return frames
