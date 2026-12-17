#!/usr/bin/env python3
"""Tanzanite patcher for the 1010music bluebox desktop, official firmware 1.5.5.
Makes a Tanzanite BLUEBOX.BIN from your own copy of the official file.
Keep a copy of the official file: installing it again is how you go back.

Copyright (C) 2026 sticknobills, sbsmnt, lexnels and contributors (NOTICE.md).
Free software under the GNU General Public License, version 3, with no warranty.
Source: https://github.com/sticknobills/bluebox-tanzanite
No third-party Python packages required. The input file is never overwritten.
"""
import argparse,base64,hashlib,json,os,pathlib,sys
MANIFEST=json.loads(__MANIFEST_JSON__)
def transform(data):
    if len(data)!=MANIFEST['size'] or hashlib.sha256(data).hexdigest()!=MANIFEST['stock_sha256']:
        raise ValueError('Firmware mismatch. Expected the original desktop 1.5.5 BLUEBOX.BIN. Modified, Eurorack and other versions are refused.')
    output=bytearray(data)
    for p in MANIFEST['patches']:
        new=base64.b64decode(p['new']);o=p['offset']
        if o<0 or o+len(new)>len(output):raise ValueError('Patch bounds invalid: '+p['name'])
        output[o:o+len(new)]=new
    if hashlib.sha256(output).hexdigest()!=MANIFEST['patched_sha256']:raise ValueError('Output integrity check failed')
    return bytes(output)
def main():
    ap=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('firmware',type=pathlib.Path,help='The official desktop 1.5.5 BLUEBOX.BIN')
    ap.add_argument('--output',type=pathlib.Path,help='New output file; existing files are never overwritten')
    ap.add_argument('--check',action='store_true',help='Validate and simulate without writing a firmware file')
    a=ap.parse_args()
    try:
        out=transform(a.firmware.read_bytes())
        print('Input and output verified.')
        print('Output SHA256:',hashlib.sha256(out).hexdigest())
        if a.check:
            print('Check only: no firmware file was written.');return 0
        dest=a.output or pathlib.Path('modded')/'BLUEBOX.BIN'
        if dest.resolve()==a.firmware.resolve():raise ValueError('Output cannot be the input')
        if dest.exists():raise ValueError('Output already exists; choose a new path: '+str(dest))
        dest.parent.mkdir(parents=True,exist_ok=True)
        # Exclusive create also protects against a race after the exists check.
        with dest.open('xb') as f:
            try:
                f.write(out);f.flush();os.fsync(f.fileno())
            except BaseException:
                f.close();dest.unlink(missing_ok=True);raise
        print('Wrote:',dest)
        print('Keep a copy of the official BLUEBOX.BIN, and back up your SD card before installing.')
        return 0
    except (OSError,ValueError) as e:
        print('ERROR:',e,file=sys.stderr);return 1
if __name__=='__main__':raise SystemExit(main())
