"""Black box tests for the arm1136 build. Real game loop, file framebuffer, FIFO keys."""
from pathlib import Path
import contextlib
import fcntl
import os
import signal
import socket
import struct
import subprocess as sp
import sys
import tempfile
import time
import xml.etree.ElementTree as ET

cmd = [os.getenv("QEMU", "qemu-arm"), "-cpu", "arm1136", str(Path(sys.argv[1]).resolve())]
baseline = bytes(range(256)) * 4800


def wait_for(predicate, seconds=4):
    stop = time.monotonic() + seconds
    while time.monotonic() < stop:
        if predicate():
            return
        time.sleep(0.02)
    raise AssertionError("Zeitlimit " + str(predicate))


def press(code, repeat=False):
    for value in ((1, 1, 2, 0) if repeat else (1, 0)):
        os.write(keys, struct.pack("<IIHHi", 0, 0, 1, code, value))


def grab_free():
    try:
        fcntl.flock(keys, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        return False
    fcntl.flock(keys, fcntl.LOCK_UN)
    return True


@contextlib.contextmanager
def process(*args, **kw):
    p = sp.Popen(cmd + list(args), cwd=root, **kw)
    try:
        yield p
    finally:
        if p.poll() is None:
            p.terminate()
            p.wait(timeout=4)


def session_check():
    with process() as app:
        wait_for(lambda: fb.read_bytes() != baseline and not grab_free())
        assert sp.run(cmd, cwd=root, timeout=4).returncode == 4, "Doppelstart"
        time.sleep(.15)
        image = fb.read_bytes()
        assert image[3::4] == b"\xff" * (640 * 480)
        assert all(image[i:i+2560] == image[i+2560:i+5120] for i in range(0,len(image),5120))
        assert image[0:2560:8] == image[4:2560:8]
        press(0x201, True)
        press(0x20c)
        press(0x223)
        press(0x20d)
        wait_for(lambda: (root / "arcade.sav").exists())
        data = (root / "arcade.sav").read_bytes()
        assert struct.unpack_from("<III", data) == (0x43413034, 1, 0x101)
        # Navigate to page 2 (all 9 tiles are native arcade games)
        press(0x224); press(0x224); press(0x224)
        time.sleep(.08)
        headers = set()
        for i in range(8):
            press(0x202+i)
            time.sleep(.16)
            assert app.poll() is None
            # Exclude FPS, timing and animated background.
            headers.add(b"".join(fb.read_bytes()[y*2560:y*2560+640] for y in (16,20,26)))
            press(0x20c)
            time.sleep(.05)
            press(0x20c)
            press(0x20b)
            time.sleep(.12)
        assert len(headers) == 8
        press(0x22b)
        assert app.wait(4) == 0
    assert fb.read_bytes() == baseline and grab_free()
    print("PASS 8 titles via FIFO, duplicate/repeat keys, exclusive access, saved settings, hangup and exact restore")
    with process() as app:
        wait_for(lambda: fb.read_bytes() != baseline and not grab_free())
        app.send_signal(signal.SIGTERM)
        assert app.wait(4) == 0
    assert fb.read_bytes() == baseline and grab_free()
    print("PASS signal cleanup")
    fb.write_bytes(b"wrong geometry")
    assert sp.run(cmd,cwd=root,timeout=4).returncode == 3
    assert fb.read_bytes() == b"wrong geometry"
    fb.write_bytes(baseline)


def xml_check():
    with socket.socket() as listener, socket.socket(type=socket.SOCK_DGRAM) as receiver:
        receiver.bind(("127.0.0.1",20480))
        receiver.settimeout(.18)
        listener.bind(("127.0.0.1",0))
        listener.listen()
        for path,tag in (("launch","CiscoIPPhoneMenu"),("sound","CiscoIPPhoneExecute"),
                         ("hub","CiscoIPPhoneExecute"),
                         ("stop","CiscoIPPhoneExecute"), ("silent","CiscoIPPhoneText"),
                         ("play","CiscoIPPhoneText")):
            with socket.create_connection(listener.getsockname(), timeout=4) as client:
                parent,_ = listener.accept()
                with parent, process("--xml",stdin=parent,stdout=parent) as app:
                    client.sendall(f"GET /{path} HTTP/1.0\r\n\r\n".encode())
                    payload = client.makefile("rb").read()
                    header, body = payload.split(b"\r\n\r\n",1)
                    assert f"Content-Length: {len(body)}".encode() in header
                    xml = ET.fromstring(body)
                    assert xml.tag == tag
                    if path == "launch":
                        assert [i.text for i in xml.findall("MenuItem/Name")] == ["With Sound","Silent","Stop Audio"]
                    if path in ("sound","hub"):
                        assert [i.get("URL") for i in xml.findall("ExecuteItem")] == [
                            "RTPRx:127.0.0.1:20480:35:0", "http://127.0.0.1:8096/play"]
                    if path in ("play","silent"):
                        wait_for(lambda: not grab_free() and fb.read_bytes()!=baseline)
                        press(0x224)
                        if path=="play":
                            packets = [receiver.recv(2048) for _ in range(12)]
                            for i,p in enumerate(packets):
                                assert len(p)==172 and p[:2]==bytes((128,0))
                                assert struct.unpack_from(">HI",p,2)==(i,i*160)
                            assert any(p[12:] != bytes([255])*160 for p in packets)
                        else:
                            try:
                                receiver.recv(2048)
                            except socket.timeout:
                                pass
                            else:
                                raise AssertionError("Unexpected packet in silent mode")
                        press(0x22b)
                    assert app.wait(4)==0 and grab_free() and fb.read_bytes()==baseline
    print("PASS six local XML requests and both launch modes")


with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    fb = root / "lab.fb"
    fb.write_bytes(baseline)
    os.mkfifo(root / "lab.keys")
    keys = os.open(root / "lab.keys", os.O_RDWR | os.O_NONBLOCK)
    try:
        session_check()
        if "--no-sockets" not in sys.argv:
            xml_check()
    finally:
        os.close(keys)
