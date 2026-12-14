"""Probe UART3 and CH582. --test-keys sends four short HID presses."""
import argparse
import csv
import struct
import time
from pathlib import Path

from probe_v2 import Probe

FIELDS = ("version", "flags", "candidate", "active", "usage", "ack_key",
          "ack_flags", "stable", "frame", "x_milli", "y_milli", "peak",
          "ack_age_ms", "ack_count")
MOTION_FIELDS = ("last_motion", "algorithm_state", "motion_mode", "motion_count", "motion_sequence")
SPEED_FIELDS = ("min_speed", "last_speed", "slow_swipes", "last_swipe", "last_swipe_rejected")
SETTING_FIELDS = ("min_speed_y", "orientation")
OPTICAL_FIELDS = ("integration_us", "range_start", "range_hold", "optical_period_us")
REVERSE_FIELDS = ("reverse_ratio", "return_rejected", "return_swipes")
STREAM_FIELDS = ("extra_gestures", "pixel_stride", "debug_baud")
COMBINED_FIELDS = ("hand_directions", "direction_source", "voice_state")
ARROWS = {"up":0x26, "down":0x28, "left":0x25, "right":0x27}


class PadProbe(Probe):
    def __init__(self, port, baud, host_keys=False):
        super().__init__(port, baud)
        self.statuses = []
        self.frame_orientation = None
        self.frame_sequences = []
        self.started = time.monotonic()
        self.host_edges = []
        self.host_pressed = set()
        self.read_key = None
        if host_keys:
            from ctypes import windll
            self.read_key = windll.user32.GetAsyncKeyState
            self.s.timeout = .01

    def read(self):
        super().read()
        if self.read_key is not None:
            pressed = {name for name, vk in ARROWS.items() if self.read_key(vk) & 0x8000}
            for name in sorted(pressed ^ self.host_pressed):
                self.host_edges.append((time.monotonic() - self.started, name, name in pressed))
            self.host_pressed = pressed

    def on_pad(self, payload):
        if payload and (len(payload),payload[0]) in ((28,1),(36,2),(48,3),(60,4),(64,5),(72,6),(80,7),(88,8),(92,9)):
            values = struct.unpack_from("<8BIhhiII", payload)
            status = dict(zip(FIELDS, values), time=time.monotonic() - self.started)
            if payload[0] >= 3:
                status.update(zip(MOTION_FIELDS, struct.unpack_from("<BBBxII", payload, 36)))
            if payload[0] >= 4:
                status.update(zip(SPEED_FIELDS, struct.unpack_from("<HHIBB", payload, 48)))
            if payload[0] >= 5:
                status.update(zip(SETTING_FIELDS, struct.unpack_from("<HB", payload, 60)))
            if payload[0] >= 6:
                status.update(zip(OPTICAL_FIELDS, struct.unpack_from("<4H", payload, 64)))
            if payload[0] >= 7:
                status.update(zip(REVERSE_FIELDS, struct.unpack_from("<BBxxI", payload, 72)))
            if payload[0] >= 8:
                status.update(zip(STREAM_FIELDS, struct.unpack_from("<BBxxI", payload, 80)))
            if payload[0] == 9:
                status.update(zip(COMBINED_FIELDS, struct.unpack_from("<3B",payload,88)))
            self.statuses.append(status)

    def on_gesture(self, payload):
        if len(payload) >= 40:
            self.frame_orientation = payload[9]
            self.frame_sequences.append(struct.unpack_from("<I",payload,36)[0])

    def read_for(self, seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            self.read()

    def handshake(self):
        self.s.write(b"\nstream off\nproto 2\n")
        time.sleep(.25)
        self.s.read(self.s.in_waiting)
        assert self.command("ping") == "ack", "UART3 protocol handshake failed"


def test_keys(probe):
    for name, usage in (("up", 0x52), ("down", 0x51), ("left", 0x50), ("right", 0x4f)):
        first = len(probe.statuses)
        first_host = len(probe.host_edges)
        response = probe.command(f"pad test {name}")
        assert response == f"OK pad test {name} 125ms", response
        probe.read_for(.5)
        states = probe.statuses[first:]
        requested = any(s["usage"] == usage and s["flags"] & 4 for s in states)
        ack = any(s["usage"] == usage and s["ack_key"] == usage and s["ack_age_ms"] < 100
                  for s in states)
        applied = any(s["usage"] == usage and s["ack_key"] == usage and s["ack_flags"] & 3 == 3
                      and s["ack_age_ms"] < 250 for s in states)
        release = any(s["usage"] == 0 and s["ack_key"] == 0 and s["ack_age_ms"] < 100
                      for s in states[1:])
        print(f"{name}: requested={requested} CH582_ack={ack} HID_applied={applied} released={release}",
              flush=True)
        if probe.read_key is not None:
            edges = probe.host_edges[first_host:]
            print("Windows:", edges, flush=True)
            assert [down for _, key, down in edges if key==name] == [True,False], f"Windows key pair missing: {name}"
        assert requested and ack and release, f"UART gesture test failed: {name}"

def check_range(probe):
    probe.read_for(.2)
    saved = probe.statuses[-1]
    original = (saved["integration_us"], saved["range_start"], saved["range_hold"])
    periods = []
    try:
        for integration, start, hold, register in ((25,240,170,"24"),(50,400,300,"26")):
            command = f"range set {integration} {start} {hold}"
            assert probe.command(command) == f"OK range {integration} {start} {hold}"
            probe.read_for(.6)
            snapshot = probe.statuses[-1]
            assert (snapshot["integration_us"],snapshot["range_start"],snapshot["range_hold"]) == (integration,start,hold)
            assert probe.command("reg read 3 1") == register
            periods.append(snapshot["optical_period_us"])
            print(f"range {integration}us {start}/{hold}: period={periods[-1]}us register=0x{register}", flush=True)
        assert periods[1] > periods[0]
        assert probe.command("range set 50 170 240").startswith("ERR")
        assert probe.command("range set 100 400 300").startswith("ERR")
    finally:
        restore = " ".join(map(str,original))
        assert probe.command("range set " + restore) == "OK range " + restore


def check_reverse(probe):
    probe.read_for(.2)
    saved = probe.statuses[-1]["reverse_ratio"]
    try:
        for ratio in (0, 90, 150):
            assert probe.command(f"pad reverse {ratio}") == f"OK pad reverse {ratio}"
            probe.read_for(.25)
            assert probe.statuses[-1]["reverse_ratio"] == ratio
        assert probe.command("pad reverse 151").startswith("ERR")
        assert probe.command("pad reverse -1").startswith("ERR")
        assert probe.command("pad reverse") == "pad reverse 150"
    finally:
        assert probe.command(f"pad reverse {saved}") == f"OK pad reverse {saved}"
    probe.read_for(.25)
    assert probe.statuses[-1]["reverse_ratio"] == saved
    print(f"reverse peak speed ratio: default/readback={saved}, set 0/90/150, range and restore PASS")


def check_gestures(probe):
    probe.read_for(.2)
    saved = probe.statuses[-1]["extra_gestures"]
    try:
        click = 0 if "direction_source" in probe.statuses[-1] else 1
        for mask, context in ((0,0x2080),(1,0x2082),(2,0x2084),(4,0x2080|click),(8,0x2080|click),(15,0x2086|click)):
            assert probe.command(f"pad gestures {mask}") == f"OK pad gestures {mask}"
            probe.read_for(.2)
            assert probe.statuses[-1]["extra_gestures"] == mask
            assert f"context=0x{context:x} " in probe.command("status")
        assert probe.command("pad gestures 16").startswith("ERR")
    finally:
        assert probe.command(f"pad gestures {saved}") == f"OK pad gestures {saved}"
    print(f"gesture switches: default/readback={saved}, independent masks and bounds PASS")


def check_full_rate(probe, baud):
    probe.read_for(.2)
    saved = probe.statuses[-1]
    original = (saved["integration_us"], saved["range_start"], saved["range_hold"])
    assert saved["debug_baud"] == baud and saved["pixel_stride"] == 1
    try:
        for integration in (25,50):
            assert probe.command(f"range set {integration} 400 300") == f"OK range {integration} 400 300"
            probe.read_for(.5)
            first = len(probe.frame_sequences)
            start = time.monotonic()
            probe.read_for(5)
            seconds = time.monotonic()-start
            sequences = probe.frame_sequences[first:]
            fps = len(sequences)/seconds
            gaps = sum(((b-a)&0xffffffff) != 1 for a,b in zip(sequences,sequences[1:]))
            measured_period=probe.statuses[-1]["optical_period_us"]
            expected = 76 if integration==25 else 50
            print(f"full rate {integration}us: {len(sequences)} frames, {fps:.2f} FPS, "
                  f"sequence gaps={gaps}, baud={baud}, reported period={measured_period}us", flush=True)
            assert not gaps and abs(fps-expected)<expected*.08
    finally:
        restore = " ".join(map(str,original))
        assert probe.command("range set "+restore) == "OK range "+restore


def check_combined(probe, baud):
    probe.read_for(.2)
    initial = probe.statuses[-1]
    print(f"defaults: source={initial['direction_source']} hands={initial['hand_directions']} "
          f"optional={initial['extra_gestures']} ratio={initial['reverse_ratio']}", flush=True)
    def setting(command, field, value):
        assert probe.command(command).startswith("OK"), command
        probe.read_for(.15)
        assert probe.statuses[-1][field] == value, (field,value,probe.statuses[-1][field])
    try:
        setting("pad gestures 5 0","hand_directions",0)
        assert probe.statuses[-1]["extra_gestures"] == 5
        setting("pad gestures 0 1","hand_directions",1)
        assert probe.command("pad source 0").startswith("ERR")
        setting("pad source 2","direction_source",2)
        setting("pad source 3","direction_source",3)
        probe.read_for(1.4)
        assert probe.statuses[-1]["voice_state"] == 1
        mic_before=probe.command("voice status")
        assert "error=0 enabled=1 selftest=1" in mic_before
        print(mic_before,flush=True)
        check_full_rate(probe,baud)
        mic_after=probe.command("voice status")
        print(mic_after,flush=True)
        before = int(mic_before.split(" samples=")[1].split()[0])
        after = int(mic_after.split(" samples=")[1].split()[0])
        errors=lambda line: tuple(int(line.split(f" {key}=")[1].split()[0])
                                  for key in ("rx_drop","fifo_overrun"))
        assert after-before>140000 and errors(mic_after)==errors(mic_before)
        assert probe.command("voice test") == "OK voice selftest requested"
        probe.read_for(1.5)
        assert any(event[6] == 1 for event in probe.events)
    finally:
        assert probe.command(f"pad gestures {initial['extra_gestures']} {initial['hand_directions']}").startswith("OK")
        setting(f"pad source {initial['direction_source']}","direction_source",initial["direction_source"])
    print("dual-input source, hand checkbox, microphone and CNN known-answer test PASS",flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="COM6")
    parser.add_argument("--baud", type=int, default=921600)
    parser.add_argument("--seconds", type=float, default=3)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--test-keys", action="store_true")
    mode.add_argument("--enable", action="store_true", help="enable gesture HID during capture")
    parser.add_argument("--capture", type=Path)
    parser.add_argument("--host-keys", action="store_true", help="observe Windows arrow down/up states")
    parser.add_argument("--map", type=int, nargs=4, metavar=("X", "Y", "SPAN_X", "SPAN_Y"))
    parser.add_argument("--check-motion", action="store_true")
    parser.add_argument("--check-speed", action="store_true")
    parser.add_argument("--check-orientation", action="store_true")
    parser.add_argument("--check-range", action="store_true")
    parser.add_argument("--check-reverse", action="store_true")
    parser.add_argument("--check-gestures", action="store_true")
    parser.add_argument("--check-full-rate", action="store_true")
    parser.add_argument("--check-combined", action="store_true")
    args = parser.parse_args()
    probe = PadProbe(args.port, args.baud, args.host_keys)
    try:
        probe.handshake()
        for command in ("status","pad status","pad off","stream on"):
            print(probe.command(command), flush=True)
        if args.map:
            response = probe.command("pad map " + " ".join(map(str,args.map)))
            print(response, flush=True)
            assert response.startswith("OK pad map"), response
        if args.check_motion:
            for command, motion_mode, enabled in (("mode tracking", 0, 0), ("pad on", 1, 1), ("pad off", 1, 0)):
                response = probe.command(command)
                probe.read_for(.2)
                snapshot = probe.statuses[-1]
                print(f"{command}: {response}, motion_mode={snapshot.get('motion_mode')}, HID={snapshot['flags'] & 1}", flush=True)
                assert snapshot.get("motion_mode") == motion_mode and snapshot["flags"] & 1 == enabled
        if args.check_speed:
            probe.read_for(.2)
            saved = probe.statuses[-1]
            original_speed = saved["min_speed"]
            speed_y = saved.get("min_speed_y")
            changed = "220 340" if speed_y is not None else "220"
            restore = f"{original_speed} {speed_y}" if speed_y is not None else str(original_speed)
            try:
                reply = probe.command("pad speed " + changed)
                probe.read_for(.2)
                assert reply == "OK pad speed " + changed
                assert probe.statuses[-1]["min_speed"] == 220
                assert probe.command("pad speed 1001").startswith("ERR")
                if speed_y is not None:
                    assert probe.statuses[-1]["min_speed_y"] == 340
                    assert probe.command("pad speed 100 1001").startswith("ERR")
                print(f"speed threshold: {restore} -> {changed}, telemetry and invalid range PASS", flush=True)
            finally:
                probe.command("pad speed " + restore)
        if args.check_orientation:
            probe.read_for(.2)
            saved = probe.statuses[-1]["orientation"]
            try:
                for turns in range(4):
                    command=f"orient {90*turns}"
                    assert probe.command(command) == "OK " + command
                    probe.read_for(.2)
                    assert probe.statuses[-1]["orientation"] == turns
                    assert probe.frame_orientation == (turns if turns & 1 else 0)
                    print(f"orientation {turns*90}: telemetry={turns}, pixel packet={probe.frame_orientation}", flush=True)
                assert probe.command("flip 1") == "flip=0"
                probe.read_for(.2)
                assert probe.statuses[-1]["orientation"] == 2
                assert probe.command("orient 45").startswith("ERR")
            finally:
                probe.command(f"orient {saved*90}")
        if args.check_range:
            check_range(probe)
        if args.check_reverse:
            check_reverse(probe)
        if args.check_gestures:
            check_gestures(probe)
        if args.check_full_rate:
            check_full_rate(probe,args.baud)
        if args.check_combined:
            check_combined(probe,args.baud)
        probe.read_for(.4)
        if args.enable:
            response = probe.command("pad on")
            print(response, flush=True)
            assert response == "OK pad on"
        print(probe.command("forcecal"), flush=True)
        probe.read_for(.4)
        print("capture running", flush=True)
        if args.test_keys:
            test_keys(probe)
        probe.read_for(args.seconds)
        print(f"active directions={sorted({s['active'] for s in probe.statuses})}; "
              f"tracking reports={sum(bool(s['flags'] & 2) for s in probe.statuses)}", flush=True)
        motions = {(s["motion_sequence"],s["last_motion"]) for s in probe.statuses if s.get("last_motion")}
        if any(s.get("motion_mode") for s in probe.statuses):
            print(f"motion_events={sorted(motions)}", flush=True)
        for command in ("status", "pad status"):
            print(probe.command(command), flush=True)
        print(f"pixel_frames={probe.gestures} status_frames={len(probe.statuses)} "
              f"corrupt_bytes={probe.bad}", flush=True)
        assert probe.gestures and probe.statuses and not probe.bad
    finally:
        try:
            probe.command("pad off")
            probe.command("stream off")
        finally:
            probe.close()
            if args.capture:
                with args.capture.open("w", newline="", encoding="utf-8") as handle:
                    writer = csv.DictWriter(handle, fieldnames=("time", *FIELDS, *MOTION_FIELDS, *SPEED_FIELDS, *SETTING_FIELDS, *OPTICAL_FIELDS, *REVERSE_FIELDS, *STREAM_FIELDS, *COMBINED_FIELDS))
                    writer.writeheader()
                    writer.writerows(probe.statuses)
                if probe.read_key is not None:
                    with args.capture.with_suffix(".keys.csv").open("w", newline="", encoding="utf-8") as handle:
                        writer = csv.writer(handle)
                        writer.writerow(("time", "direction", "down"))
                        writer.writerows(probe.host_edges)


if __name__ == "__main__":
    main()
