import struct
import unittest
from gesture_protocol import Decoder
from monitor import command_allowed

def packet(seq=17):
    b=bytearray(160); b[0:2]=b'\xff\xff'; b[2]=9; b[3]=1; b[14]=255; b[19]=2
    struct.pack_into('>h',b,6,-32768)
    struct.pack_into('<f',b,10,1.25); struct.pack_into('<f',b,15,-2.5)
    struct.pack_into('<fffII',b,20,90.,1.,2.,500,seq)
    struct.pack_into('>60h',b,40,-32768,-1,32767,*range(57))
    return b

class ProtocolTest(unittest.TestCase):
    def test_partial_and_multiple_frames(self):
        d=Decoder(); payload=b'boot message\n'+packet()+packet(19)
        found=[]
        for byte in payload: found.extend(d.feed(bytes([byte])))
        self.assertEqual([f['sequence'] for f in found],[17,19])
        self.assertEqual(found[0]['pixels'][:3],[-32768,-1,32767])
        self.assertEqual(found[0]['gesture'],'wave')
        self.assertEqual(found[0]['region_x'],-1)
        self.assertEqual(found[0]['rotation'],90.)
    def test_corruption_resync(self):
        bad=packet(); bad[2]=254
        frames=Decoder().feed(bad+packet())
        self.assertEqual(len(frames),1)
    def test_commands(self):
        self.assertTrue(command_allowed('mode linger'))
        self.assertTrue(command_allowed('regions 3 2'))
        self.assertFalse(command_allowed('regions 0 99'))
        self.assertFalse(command_allowed('reg write 2 0'))

if __name__=='__main__': unittest.main()
