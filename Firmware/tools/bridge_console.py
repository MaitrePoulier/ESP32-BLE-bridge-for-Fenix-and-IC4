#!/usr/bin/env python3
"""Persistent serial console of the IC4 Bridge, for a session during a ride (Windows or Linux).

Opens the port ONCE and keeps it open: every open/close of the port can reset the board (CP2102N DTR/RTS drive
EN/IO0 through Q2/Q3) and a reset wipes the RR recording held in PSRAM. EN is low when RTS is asserted and DTR
is not. The open raises both lines together, then RTS is released first, then DTR: the RTS-only state never
happens and the board keeps running (tested on Linux 2026-12-21: no reset, recording kept, also at the close).
Releasing DTR first, or setting both lines before the open, reset the board. So the bridge can record alone (on
its battery) and be read when it is plugged in again.

Everything the bridge prints goes to the log file (raw, appended). Commands are sent by appending lines to the
command file, which is read from the end: from another shell, for example
    echo hrm rr >> bridge_cmd.txt                 (Windows cmd, or Linux)
    Add-Content -Encoding ascii bridge_cmd.txt 'hrm rr'     (PowerShell: its ">>" writes UTF-16, not understood)
The console's commands of interest:
    hrm status        link to the strap, battery, last heart rate
    hrm rr            RR recording summary: entries, duration, RR intervals and their sum, repeats dropped
    hrm rr dump       the whole recording: "RRLOG BEGIN n", lines t_ms,hr,rr_raw,kept, "RRLOG END"
    bridge log        event log (connections, disconnections, resets)

Extract a dump from the log into a file for test/host/rr_analyze.c:
    python bridge_console.py --extract bridge_log.txt ride.txt

Usage: python bridge_console.py COM5            (Windows; Device Manager, "Silicon Labs CP210x")
       python bridge_console.py /dev/ttyUSB0    (Linux)
Options: --log FILE (default bridge_log.txt), --cmd FILE (default bridge_cmd.txt). Needs pyserial.
"""
import argparse
import os
import re
import sys
import time


def extract(log_path, out_path):
    """Last complete RR dump of the log, written as the dump format of rr_analyze."""
    text = open(log_path, 'rb').read().decode('utf-8', 'replace').replace('\r', '')
    text = re.sub(r'\x1b\[[0-9;]*[A-Za-z]', '', text)
    end = text.rfind('RRLOG END')
    begin = text.rfind('RRLOG BEGIN', 0, end)
    if begin < 0 or end < 0:
        sys.exit('no complete RRLOG BEGIN ... RRLOG END in ' + log_path)
    open(out_path, 'w').write(text[begin:end] + 'RRLOG END\n')
    lines = text[begin:end].count('\n') - 1
    print('%s: %d lines' % (out_path, lines))


def run(port, log_path, cmd_path):
    import serial  # pyserial
    s = serial.Serial(port, 115200, timeout=0)   # The open raises DTR and RTS together
    s.rts = False   # RTS first: the state "RTS asserted, DTR not" (EN low, reset) never happens (see above)
    s.dtr = False
    log = open(log_path, 'ab', buffering=0)
    if not os.path.exists(cmd_path):
        open(cmd_path, 'w').close()
    cmd_pos = os.path.getsize(cmd_path)   # Only the commands added from now on
    print('%s open; log: %s; commands: append lines to %s; Ctrl+C to stop' % (port, log_path, cmd_path))
    tail = b''   # End of the previous read
    try:
        while True:
            data = s.read(65536)
            if data:
                # linenoise asks the cursor position: answer every request, or the prompt waits and swallows
                # the next commands. The request can be split between two reads: keep the last 3 bytes.
                seen = tail + data
                s.write(b'\x1b[1;80R' * seen.count(b'\x1b[6n'))
                tail = seen[-3:]
                log.write(data)
            size = os.path.getsize(cmd_path)
            if size > cmd_pos:
                with open(cmd_path, 'rb') as f:
                    f.seek(cmd_pos)
                    new = f.read()
                cmd_pos = size
                for line in new.decode('utf-8', 'replace').splitlines():
                    line = line.strip()
                    if line:
                        # Leading space: the first character after an idle line can be eaten; slow typing
                        for ch in (' ' + line + '\r').encode():
                            s.write(bytes([ch]))
                            time.sleep(0.005)
                        log.write(('\n[sent: %s]\n' % line).encode())
            elif size < cmd_pos:
                cmd_pos = size   # File emptied or replaced
            time.sleep(0.02)
    except KeyboardInterrupt:
        pass
    finally:
        s.close()


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('port', nargs='?')
    p.add_argument('--log', default='bridge_log.txt')
    p.add_argument('--cmd', default='bridge_cmd.txt')
    p.add_argument('--extract', nargs=2, metavar=('LOG', 'OUT'))
    a = p.parse_args()
    if a.extract:
        extract(*a.extract)
    elif a.port:
        run(a.port, a.log, a.cmd)
    else:
        p.error('give the port (COM5, /dev/ttyUSB0) or --extract LOG OUT')
