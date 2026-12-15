"""Exercise configure-time pairing in isolated copies of the component."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile

source = Path(__file__).resolve().parents[1] / "aqua-proto" / "pair.py"


def configure(root, device, expect_success=True):
    target = root / device / "aqua_pair.h"
    target.parent.mkdir(exist_ok=True)
    result = subprocess.run(
        [sys.executable, str(root / "aqua-proto" / "pair.py"), str(target)],
        capture_output=True,
    )
    if expect_success:
        result.check_returncode()
        if os.name == "posix":
            assert target.stat().st_mode & 0o077 == 0
        return target.read_bytes()
    assert result.returncode and not target.exists()
    assert b"32-byte" in result.stderr


with tempfile.TemporaryDirectory() as tmp:
    a, b = (Path(tmp) / name for name in ("first", "second"))
    for root in (a, b):
        (root / "aqua-proto").mkdir(parents=True)
        shutil.copyfile(source, root / "aqua-proto" / "pair.py")

    with ThreadPoolExecutor(max_workers=2) as pool:
        pod, tank = pool.map(lambda device: configure(a, device), ("pod", "tank"))
    seed = a / ".aqua-pair"
    assert seed.stat().st_size == 32
    if os.name == "posix":
        assert seed.stat().st_mode & 0o077 == 0
    assert pod and pod == tank == configure(a, "pod")
    assert configure(b, "tank") != pod
    (b / ".aqua-pair").write_bytes(b"invalid")
    configure(b, "pod", expect_success=False)
    assert (b / ".aqua-pair").read_bytes() == b"invalid"
print("Pairing passed: simultaneous builds, reuse, isolation and invalid seed")
