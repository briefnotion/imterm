#!/usr/bin/env python3
"""Runs a command on a pty of its own and passes bytes between it and this terminal in small pieces, slowly, both ways:
a stand-in for ssh (which cannot be had in the tests).  Usage: relay.py CHUNK DELAY_MS command args..."""
import os, pty, sys, select, time, termios, tty, fcntl, struct, signal

chunk = int(sys.argv[1])
delay = float(sys.argv[2]) / 1000.0
cmd = sys.argv[3:]

pid, master = pty.fork()
if pid == 0:
    os.execvp(cmd[0], cmd)

try:
    saved = termios.tcgetattr(0)
    tty.setraw(0)
except termios.error:
    saved = None

def size_across():
    try:
        data = fcntl.ioctl(0, termios.TIOCGWINSZ, b"\0" * 8)
        fcntl.ioctl(master, termios.TIOCSWINSZ, data)
    except OSError:
        pass
size_across()

pending_up = b""      # to the terminal
pending_down = b""    # to the program
code = 0
try:
    while True:
        wants = [0, master]
        w = []
        if pending_up: w.append(1)
        if pending_down: w.append(master)
        r, wr, _ = select.select(wants, w, [], 0.05)
        if 0 in r:
            d = os.read(0, 4096)
            if not d: break
            pending_down += d
        if master in r:
            try:
                d = os.read(master, 65536)
            except OSError:
                d = b""
            if not d: break
            pending_up += d
        time.sleep(delay)
        if pending_up:
            n = os.write(1, pending_up[:chunk]); pending_up = pending_up[n:]
        if pending_down:
            n = os.write(master, pending_down[:chunk]); pending_down = pending_down[n:]
        size_across()
finally:
    while pending_up:
        try:
            n = os.write(1, pending_up[:4096]); pending_up = pending_up[n:]
        except OSError:
            break
    if saved: termios.tcsetattr(0, termios.TCSADRAIN, saved)
    try:
        _, status = os.waitpid(pid, os.WNOHANG)
    except ChildProcessError:
        pass
