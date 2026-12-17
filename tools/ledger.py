"""Resource ledger for the bluebox firmware patches: who claims which flash range, backup-SRAM bytes,
external-memory pool bytes and parameter ids. Pieces from different sources (Cobalt, other community
firmwares, our own code) share these small resources; this check refuses two claims on the same place.

  python3 tools/ledger.py check      # exit 1 on any problem; run by build.sh after the patcher is built
  python3 tools/ledger.py free       # what is still free (backup SRAM gaps, pool bytes, flash patch count)

Ledger file: ledger.tsv (tab separated): kind, start, end, owner, evidence, note.
  flash   patched flash address range [start, end). One row for every patch in patch_manifest.json.
  sram    backup SRAM byte offset range [start, end) from 0x38800000, 0x1000 bytes. Keep one writer per
          32-byte cache line where the audio processor (which caches it) shares data with the interface processor.
  pool    external-memory pool bytes taken at start-up, as running offsets in the order of the rows
          (first row 0 to its size, the next row from there): the total is what counts.
  id      parameter / message id range [start, end).
  axi     AXI SRAM address range [start, end) in the audio processor's free block 0x2404B7C0-0x2404FF00 (18,240
          bytes; our notes; 1.5.5 (bench/memuse.py, 2026-12-15): above the main stack's top 0x2404B7B0, below the DMA pool's
          bound 0x24050000, keeping the top 256 bytes for the reset stack SystemInit uses; Firmware facts, Audio
          engine). Watched at run time 2026-12-01: only Pads view and that reset-stack word write in it.
Rules checked: no overlap inside a kind; every patch in the manifest has exactly one flash row and every flash
row has a patch; flash rows lie inside the update file's flash span 0x08040000-0x0814FFFF (never the bootloader
below 0x08040000); sram rows lie inside 0x0-0x1000; axi rows lie inside the free block; the pool claims fit in the pool free after official
start-up (1,581,056 bytes, measured in the emulator 2026-11-12).
"""
import json, pathlib, sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
LEDGER = ROOT / "ledger.tsv"
MANIFEST = ROOT / "patch_manifest.json"
FLASH_LO, FLASH_HI = 0x08040000, 0x08150000
SRAM_SIZE = 0x1000
POOL_FREE = 1_581_056
AXI_LO, AXI_HI = 0x2404B7C0, 0x2404FF00
KINDS = ("flash", "sram", "pool", "id", "heap", "axi")   # heap: the interface processor's external-memory heap, by size (start 0-based)


def load(path=LEDGER):
    rows = []
    for n, line in enumerate(pathlib.Path(path).read_text().splitlines(), 1):
        if not line.strip() or line.startswith("#"):
            continue
        f = line.split("\t")
        if len(f) != 6:
            raise ValueError(f"{path}:{n}: expected 6 tab-separated fields, found {len(f)}")
        kind, start, end, owner, evidence, note = f
        rows.append(dict(kind=kind, start=int(start, 0), end=int(end, 0), owner=owner, evidence=evidence, note=note, line=n))
    return rows


def check(rows, manifest_path=MANIFEST):
    """Return a list of problems (empty = ledger is consistent)."""
    bad = []
    for r in rows:
        if r["kind"] not in KINDS:
            bad.append(f"line {r['line']}: unknown kind {r['kind']!r}")
        if r["end"] <= r["start"]:
            bad.append(f"line {r['line']}: empty or reversed range {r['start']:#x}-{r['end']:#x}")
    for kind in KINDS:
        rs = sorted((r for r in rows if r["kind"] == kind), key=lambda r: (r["start"], r["end"]))
        for a, b in zip(rs, rs[1:]):
            if b["start"] < a["end"]:
                bad.append(f"{kind}: {a['owner']} ({a['note']}, line {a['line']}) and {b['owner']} ({b['note']}, line {b['line']}) "
                           f"overlap at {b['start']:#x}-{min(a['end'], b['end']):#x}")
    for r in rows:
        if r["kind"] == "flash" and not (FLASH_LO <= r["start"] and r["end"] <= FLASH_HI):
            bad.append(f"line {r['line']}: flash range {r['start']:#x}-{r['end']:#x} is outside the update file's span "
                       f"{FLASH_LO:#x}-{FLASH_HI:#x} (the bootloader is below it)")
        if r["kind"] == "axi" and not (AXI_LO <= r["start"] and r["end"] <= AXI_HI):
            bad.append(f"line {r['line']}: AXI SRAM range {r['start']:#x}-{r['end']:#x} is outside the free block "
                       f"{AXI_LO:#x}-{AXI_HI:#x}")
        if r["kind"] == "sram" and not (0 <= r["start"] and r["end"] <= SRAM_SIZE):
            bad.append(f"line {r['line']}: backup SRAM range {r['start']:#x}-{r['end']:#x} is outside 0-{SRAM_SIZE:#x}")
    pool = sum(r["end"] - r["start"] for r in rows if r["kind"] == "pool")
    if pool > POOL_FREE:
        bad.append(f"pool: claims total {pool} bytes, more than the {POOL_FREE} free after official start-up")
    if pathlib.Path(manifest_path).exists():
        m = json.load(open(manifest_path))
        import base64
        patches = {(p["address"], p["address"] + len(base64.b64decode(p["new"]))) for p in m["patches"]}
        flash = {(r["start"], r["end"]) for r in rows if r["kind"] == "flash"}
        for a, b in sorted(patches - flash):
            bad.append(f"flash: patch {a:#x}-{b:#x} has no ledger row; add one (owner, evidence, note)")
        for a, b in sorted(flash - patches):
            bad.append(f"flash: ledger row {a:#x}-{b:#x} has no patch in {pathlib.Path(manifest_path).name}")
    return bad


def free(rows):
    out = []
    taken = sorted((r["start"], r["end"]) for r in rows if r["kind"] == "sram")
    pos = 0
    for a, b in taken:
        if a > pos:
            out.append(f"sram  free {pos:#06x}-{a:#06x} ({a - pos} bytes)")
        pos = max(pos, b)
    if pos < SRAM_SIZE:
        out.append(f"sram  free {pos:#06x}-{SRAM_SIZE:#06x} ({SRAM_SIZE - pos} bytes)")
    pool = sum(r["end"] - r["start"] for r in rows if r["kind"] == "pool")
    out.append(f"pool  claimed {pool} bytes, {POOL_FREE - pool} left of {POOL_FREE}")
    axi = sum(r["end"] - r["start"] for r in rows if r["kind"] == "axi")
    out.append(f"axi   claimed {axi} bytes, {AXI_HI - AXI_LO - axi} left of {AXI_HI - AXI_LO} (0x2404B7C0-0x2404FF00)")
    out.append(f"flash {sum(1 for r in rows if r['kind'] == 'flash')} patch rows")
    return out


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "check"
    rows = load()
    if cmd == "check":
        problems = check(rows)
        for p in problems:
            print("LEDGER", p)
        print("ledger ok" if not problems else f"ledger: {len(problems)} problem(s)")
        sys.exit(1 if problems else 0)
    elif cmd == "free":
        print("\n".join(free(rows)))
    else:
        sys.exit("usage: ledger.py check|free")
