"""Resource ledger check (tools/ledger.py): the real ledger passes, and each kind of collision is refused.
No firmware file needed (the argument that run_checks.py passes is ignored)."""
import copy, importlib.util, json, pathlib, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("ledger", ROOT / "tools" / "ledger.py")
L = importlib.util.module_from_spec(spec)
spec.loader.exec_module(L)
fails = 0


def check(cond, msg):
    global fails
    print(("PASS " if cond else "FAIL ") + msg)
    fails += 0 if cond else 1


rows = L.load()
check(L.check(rows) == [], "the real ledger is consistent with patch_manifest.json")


def refused(name, mutate, manifest=None, expect=None):
    r = copy.deepcopy(rows)
    mutate(r)
    path = L.MANIFEST
    if manifest is not None:
        t = tempfile.NamedTemporaryFile("w", suffix=".json", delete=False)
        json.dump(manifest, t)
        t.close()
        path = t.name
    bad = L.check(r, path)
    check(bool(bad) and (expect is None or any(expect in b for b in bad)), f"refused: {name}" + (f" ({bad[0][:70]})" if bad else " (NOT refused)"))


first_flash = next(r for r in rows if r["kind"] == "flash")
code_run = next(r for r in rows if r["kind"] == "flash" and r["end"] - r["start"] > 1000)
sram = [r for r in rows if r["kind"] == "sram"][0]


def add(kind, start, end, owner="test", note="test"):
    return lambda r: r.append(dict(kind=kind, start=start, end=end, owner=owner, evidence="test", note=note, line=9999))


refused("a flash claim inside another piece's code", add("flash", code_run["start"] + 16, code_run["start"] + 32), expect="overlap")
refused("a flash claim over the bootloader", add("flash", 0x08000000, 0x08000100), expect="bootloader")
refused("a flash claim beyond the update file", add("flash", 0x08150000, 0x08150010), expect="outside")
refused("a flash row with no patch", add("flash", 0x080F0000, 0x080F0010), expect="no patch")
refused("a patch with no ledger row", lambda r: r.remove(first_flash), expect="no ledger row")
refused("a backup SRAM claim over a used line", add("sram", sram["start"], sram["start"] + 4), expect="overlap")
refused("a backup SRAM claim past the end", add("sram", 0xFF0, 0x1010), expect="outside")
refused("an id claimed twice", add("id", 0x1a0, 0x1a1), expect="overlap")
refused("a pool claim larger than the pool", add("pool", 973056, 973056 + 700000), expect="pool")
m = json.load(open(L.MANIFEST))
m2 = copy.deepcopy(m)
m2["patches"].append(dict(m["patches"][0], address=0x080F1000))
refused("a new patch that nobody claimed", lambda r: None, manifest=m2, expect="no ledger row")
sys.exit(1 if fails else 0)
