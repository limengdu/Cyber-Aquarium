"""Use the same per-project key for the independently built devices."""
import hashlib
import os
from pathlib import Path
import secrets
import sys
import tempfile

directory = Path(__file__).resolve().parent.parent
seed_file = directory / ".aqua-pair"
if not seed_file.exists():
    with tempfile.NamedTemporaryFile(dir=directory, prefix=".aqua-pair.") as pending:
        pending.write(secrets.token_bytes(32))
        pending.flush()
        try:
            os.link(pending.name, seed_file)
        except FileExistsError:
            pass
seed = seed_file.read_bytes()
if len(seed) != 32:
    raise SystemExit("Expected a 32-byte .aqua-pair file")

def derive(label, size):
    return hashlib.sha256(label + seed).digest()[:size]

def array(name, data):
    return f"static const uint8_t {name}[{len(data)}] = {{{', '.join(map(str, data))}}};\n"

header = (
    array("aqua_pmk", derive(b"pmk", 16)) +
    array("aqua_lmk", derive(b"lmk", 16)) +
    f"#define AQUA_GROUP {int.from_bytes(derive(b'group', 4), 'little')}u\n"
).encode("ascii")

target = Path(sys.argv[1])
with tempfile.NamedTemporaryFile(dir=target.parent, prefix=".aqua-pair.", delete=False) as pending:
    pending.write(header)
os.replace(pending.name, target)
