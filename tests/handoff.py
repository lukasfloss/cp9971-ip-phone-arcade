"""Black-box test for the local Freedoom launcher and exclusive device ownership."""
import contextlib
import fcntl
import os
from pathlib import Path
import select
import socket
import struct
import subprocess as sp
import sys
import tempfile
import time

qemu = [os.getenv("QEMU", "qemu-arm"), "-cpu", "arm1136"]
lab = str(Path(sys.argv[1]).resolve())
fixture = os.getenv("FREEDOOM_FIXTURE")
baseline = bytes(range(256)) * 4800
marker = b"\x5a" * len(baseline)
silent = (b"<CiscoIPPhoneText><Title>Freedoom</Title><Text>Freedoom wird geladen. "
          b"Bitte ca. 25 Sekunden warten. Beenden mit der roten Auflegen-Taste.</Text></CiscoIPPhoneText>")
audio = (b'<CiscoIPPhoneExecute><ExecuteItem Priority="0" URL="RTPRx:127.0.0.1:20480:35:0"/>'
         b'<ExecuteItem Priority="0" URL="http://127.0.0.1:8095/playing"/></CiscoIPPhoneExecute>')


def wait_for(predicate, description):
    limit = time.monotonic() + 5
    while time.monotonic() < limit:
        if predicate():
            return
        time.sleep(.02)
    raise AssertionError("Zeitlimit " + description)


def locked(fd):
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        return True
    fcntl.flock(fd, fcntl.LOCK_UN)
    return False


def press(keys, *codes):
    keys.write(b"".join(struct.pack("<IIHHi", 0, 0, 1, code, value)
                        for code in codes for value in (1, 0)))


def stripe(fb, x, y, width, rgb):
    offset = 4 * (2*y*640 + 2*x)
    return fb.read_bytes()[offset:offset+8*width] == struct.pack("<I", 0xff000000 | rgb) * (2*width)


@contextlib.contextmanager
def request(keys, path):
    conn, peer = listener.accept()
    with conn:
        assert peer[0] == "127.0.0.1"
        conn.settimeout(4)
        # Leave the request on the socket for the optional original inetd executable.
        wait_for(lambda: b"\r\n\r\n" in conn.recv(4096, socket.MSG_PEEK), "GET")
        line = conn.recv(4096, socket.MSG_PEEK).split(b"\r\n", 1)[0]
        assert line == f"GET /{path} HTTP/1.0".encode(), line
        assert not locked(keys), "Arcade hält beim GET noch die Tastensperre"
        conn.setblocking(True)
        yield conn


def reply(conn, body, truncate=False):
    conn.recv(4096)
    conn.sendall(b"HTTP/1.0 200 OK\r\nContent-Type: text/xml\r\n"
                 + f"Content-Length: {len(body)}\r\nConnection: close\r\n\r\n".encode()
                 + (body[:-12] if truncate else body))


def prepare_fixture(root):
    # The original launcher checks X_OK on its guard before starting play-local.
    (root / "guard").chmod(0o700)
    for name in ("game.gz", "freedoom2.wad.gz"):
        (root / name).touch()
    for name, script in (("check-fb", "exit 0"), ("play-local", """
: > ready
i=0
while [ ! -f done ]; do
    i=$((i+1))
    [ "$i" -lt 100 ] || exit 1
    sleep .05
done""")):
        path = root / name
        path.write_text("#!/bin/sh\n" + script + "\n")
        path.chmod(0o700)


def handoff(root, keys, fb, path):
    if fixture:
        prepare_fixture(root)
    with (root / "guard").open("rb") as guard:
        with request(keys, path) as conn:
            fcntl.flock(keys, fcntl.LOCK_EX | fcntl.LOCK_NB)
            if fixture:
                menu = sp.Popen(qemu + [fixture], cwd=root, stdin=conn, stdout=conn)
            else:
                fcntl.flock(guard, fcntl.LOCK_EX | fcntl.LOCK_NB)
                reply(conn, silent if path == "silent" else audio)
        try:
            if fixture:
                wait_for((root / "ready").exists, "play-local")
                assert locked(guard), "Originalmenü hat guard freigegeben"
            # Do not truncate a framebuffer that's mapped by the running app.
            with fb.open("r+b") as output:
                output.write(marker)
            time.sleep(.35)
            assert fb.read_bytes() == marker, "Arcade zeichnet während des Spiels"
            fcntl.flock(keys, fcntl.LOCK_UN)
            # The keypad is free during this part of the handoff.
            assert sp.run(qemu + [lab], cwd=root, timeout=3).returncode == 4, "Doppelstart"
            time.sleep(.2)
            assert not locked(keys) and fb.read_bytes() == marker, "Übernahme vor Freigabe von guard"
        finally:
            if fixture:
                (root / "done").touch()
                menu.wait(timeout=5)
            else:
                fcntl.flock(guard, fcntl.LOCK_UN)


def check(root, case):
    fb = root / "lab.fb"
    fb.write_bytes(baseline)
    os.mkfifo(root / "lab.keys")
    args = ["--sound"] if case in ("music", "sound") else []
    env = os.environ.copy()
    env["GBC_SAVEDIR"] = str(root)
    with (root / "lab.keys").open("r+b", buffering=0) as keys:
        if case != "missing":
            with (root / "guard").open("wb") as guard:
                fcntl.flock(guard, fcntl.LOCK_EX)
                # Independent launch during the original game's loading delay.
                assert sp.run(qemu + [lab], cwd=root, env=env, timeout=3).returncode == 4
                assert fb.read_bytes() == baseline and not locked(keys)
        app = sp.Popen(qemu + [lab] + args, cwd=root, env=env)
        try:
            def arcade():
                return fb.read_bytes()[3::4] == b"\xff" * (640*480) and locked(keys)

            wait_for(arcade, "Start")
            if case != "missing":
                with (root / "guard").open("rb") as guard:
                    assert locked(guard), "Paralleler Freedoom-Start möglich"
            if case == "missing":
                press(keys, 0x202)
            elif case == "truncated":
                with (root / "guard").open("wb") as guard:
                    press(keys, 0x202)
                    with request(keys, "silent") as conn:
                        fcntl.flock(guard, fcntl.LOCK_EX)
                        reply(conn, silent, truncate=True)
                    time.sleep(.25)
                    assert not locked(keys), "Tastatur trotz aktiver Partie übernommen"
            elif case == "busy":
                press(keys, 0x202)
                with request(keys, "silent") as conn:
                    reply(conn, b"<CiscoIPPhoneText><Text>Das Spiel laeuft bereits.</Text></CiscoIPPhoneText>")
            else:
                if case == "sound":
                    press(keys, 0x20c, 0x209, 0x224, 0x20c)
                press(keys, 0x202)
                handoff(root, keys, fb, case)
                wait_for(arcade, "Rückkehr")
                with (root / "guard").open("rb") as guard:
                    assert locked(guard), "Fehlende Sperre nach Spielende"
                # OK must start the same tile again. Reject unexpected XML.
                press(keys, 0x221)
                with request(keys, case) as conn:
                    reply(conn, b"<unexpected/>")

            wait_for(lambda: stripe(fb, 31, 40, 258, 0xff586c) and locked(keys), "Fehlerdialog")
            press(keys, 0x20b, 0x203)
            wait_for(lambda: stripe(fb, 8, 6, 3, 0x51f9bb), "Kabelwurm")
            press(keys, 0x22b)
            assert app.wait(4) == 0
            assert fb.read_bytes() == baseline and not locked(keys)
            assert not select.select([listener], [], [], 0)[0], "Unerwartete weitere Anfrage"
        finally:
            if app.poll() is None:
                app.terminate()
                app.wait(4)
    print("PASS Freedoom", case)


with socket.create_server(("127.0.0.1", 8095)) as listener:
    listener.settimeout(5)
    for case in ("silent", "music", "sound", "missing", "busy", "truncated"):
        with tempfile.TemporaryDirectory() as directory:
            check(Path(directory), case)
