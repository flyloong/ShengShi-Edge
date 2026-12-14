"""Read RF receiver counters through the Windows USB hub, leaving HID available."""
import argparse
import ctypes as ct
from ctypes import wintypes as wt
import json
import struct
import sys


FIELDS = (
    ("rx_valid", "rx_rejected", "state_fresh"),
    ("ack_queued", "ack_finished", "ack_failed"),
    ("usb_queued", "usb_completed", "usb_busy"),
    ("listen_failed", "rx_mailbox_overrun", "rf_init_status"),
)


class Hub:
    def __init__(self, interface, port):
        self.port = port
        self.kernel = ct.WinDLL("kernel32", use_last_error=True)
        self.kernel.CreateFileW.argtypes = [wt.LPCWSTR, wt.DWORD, wt.DWORD, wt.LPVOID,
                                            wt.DWORD, wt.DWORD, wt.HANDLE]
        self.kernel.CreateFileW.restype = wt.HANDLE
        self.kernel.DeviceIoControl.argtypes = [wt.HANDLE, wt.DWORD, wt.LPVOID, wt.DWORD,
                                               wt.LPVOID, wt.DWORD, ct.POINTER(wt.DWORD), wt.LPVOID]
        self.kernel.DeviceIoControl.restype = wt.BOOL
        self.kernel.CloseHandle.argtypes = [wt.HANDLE]
        self.handle = self.kernel.CreateFileW(interface, 0x40000000, 3, None, 3, 0, None)
        if self.handle == ct.c_void_p(-1).value:
            raise ct.WinError(ct.get_last_error())

    def string(self, index):
        length = 64
        header = struct.pack("<IBBHHH", self.port, 0x80, 6, 0x300 | index, 0x409, length)
        buffer = ct.create_string_buffer(header, len(header)+length)
        returned = wt.DWORD()
        ioctl = (0x22 << 16) | (260 << 2)
        if not self.kernel.DeviceIoControl(self.handle, ioctl, buffer, len(buffer),
                                           buffer, len(buffer), ct.byref(returned), None):
            raise ct.WinError(ct.get_last_error())
        response = buffer.raw[len(header):returned.value]
        if len(response)<2 or response[1]!=3 or not 2<=response[0]<=len(response) or response[0]%2:
            raise ValueError(f"Invalid USB descriptor {index}")
        return response[2:response[0]].decode("utf-16-le")

    def close(self):
        self.kernel.CloseHandle(self.handle)


def main(interface, port, probe):
    hub = Hub(interface, port)
    try:
        if hub.string(2)!="VoiceHID RF RX":
            raise ValueError("The selected USB port is not VoiceHID RF RX")
        if probe:
            print("VoiceHID RF RX")
            return
        snapshot = {}
        for index, names in enumerate(FIELDS, 4):
            try:
                text = hub.string(index)
            except OSError as exc:
                raise ValueError(f"Cannot read counter group {index}; check that the diagnostic HEX is running ({exc})") from exc
            if len(text)!=26 or not text.startswith(f"R{index}"):
                raise ValueError(f"Unexpected diagnostic descriptor {index}")
            for n, name in enumerate(names):
                snapshot[name] = int(text[2+n*8:10+n*8], 16)
        print(json.dumps(snapshot, indent=2))
    finally:
        hub.close()


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("hub_interface")
    parser.add_argument("port", type=int)
    parser.add_argument("--probe", action="store_true")
    args=parser.parse_args()
    try:
        main(args.hub_interface, args.port, args.probe)
    except (OSError, ValueError) as exc:
        sys.exit(f"USB receiver: {exc}")
