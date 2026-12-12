"""Fetch a pinned upstream FRPC release binary and verify its SHA-256."""
import argparse
import hashlib
import io
from pathlib import Path
import tarfile
import urllib.request
import zipfile

VERSION = "0.61.1"
ARTIFACTS = {
    ("windows", "amd64"): ("zip", "E0094CD0BAF03D5FF9CE9739199406871AD8788CF51E766F00AD3A9E7A836F3A"),
    ("windows", "arm64"): ("zip", "099914B6F66B1D983A9402E3A9A116BCCC683C877F6DBFBBB5C0F171B584675F"),
    ("linux", "amd64"): ("tar.gz", "BFF260B68CA7B1461182A46C4F34E9709BA32764EED30A15DD94AC97F50A2C40"),
    ("linux", "arm64"): ("tar.gz", "AF6366F2B43920EBFE6235DBA6060770399ED1FB18601E5818552BD46A7621F8"),
    ("darwin", "amd64"): ("tar.gz", "403A0EE5E92F083A863D984B7AF1E9D70BA2AAA28E87F42F1FE085ADF76B8491"),
    ("darwin", "arm64"): ("tar.gz", "3E65F13A17A284BD6013E6BB6856BC2720074CEA6094CC446C1F4C3932154C2D"),
}

def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--target-os", choices=("windows", "linux", "darwin"), required=True)
    parser.add_argument("--arch", choices=("amd64", "arm64", "x86_64", "aarch64"), required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    arch = {"x86_64": "amd64", "aarch64": "arm64"}.get(args.arch, args.arch)
    key = (args.target_os, arch)
    if key not in ARTIFACTS:
        raise SystemExit(f"Unsupported bundled FRPC target: {key}")
    suffix, expected = ARTIFACTS[key]
    os_name = "darwin" if args.target_os == "darwin" else args.target_os
    filename = f"frp_{VERSION}_{os_name}_{arch}.{suffix}"
    url = f"https://github.com/fatedier/frp/releases/download/v{VERSION}/{filename}"
    request = urllib.request.Request(url, headers={"User-Agent": "LetsPlayMC build"})
    with urllib.request.urlopen(request, timeout=90) as response:
        archive = response.read()
    digest = hashlib.sha256(archive).hexdigest().upper()
    if digest != expected:
        raise SystemExit(f"FRPC archive SHA-256 mismatch for {filename}: {digest}")
    member = "frpc.exe" if args.target_os == "windows" else "frpc"
    if suffix == "zip":
        with zipfile.ZipFile(io.BytesIO(archive)) as source:
            candidates = [name for name in source.namelist() if name.replace("\\", "/").split("/")[-1] == member]
            if len(candidates) != 1:
                raise SystemExit(f"Expected one {member} in {filename}")
            binary = source.read(candidates[0])
    else:
        with tarfile.open(fileobj=io.BytesIO(archive), mode="r:gz") as source:
            candidates = [entry for entry in source.getmembers() if entry.isfile() and entry.name.split("/")[-1] == member]
            if len(candidates) != 1:
                raise SystemExit(f"Expected one {member} in {filename}")
            stream = source.extractfile(candidates[0])
            if stream is None:
                raise SystemExit(f"Could not read {member} from {filename}")
            binary = stream.read()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(binary)
    args.output.chmod(args.output.stat().st_mode | 0o111 if args.target_os != "windows" else args.output.stat().st_mode)
    print(f"Verified FRPC {VERSION} ({args.target_os}/{arch}, SHA-256 {digest})")

if __name__ == "__main__":
    main()
