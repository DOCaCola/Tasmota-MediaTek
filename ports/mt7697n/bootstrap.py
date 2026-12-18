"""Fetch hash-pinned SDK and Windows/Linux build tools; never upload firmware."""
import hashlib
import sys
import argparse
from pathlib import Path
import tarfile
import zipfile
from bootloader import acquire as acquire_bootloader
from urllib.request import urlopen

WORK = Path(__file__).resolve().parents[3]
PACKAGES = [
    (
        "mediatek_linkit_7697-v0.10.21.tar.bz2",
        "https://github.com/MediaTek-Labs/Arduino-Add-On-for-LinkIt-SDK/releases/download/v0.10.21/mediatek_linkit_7697-v0.10.21.tar.bz2",
        "6544ffc4060cb1855dd47c6273fd5cf38be466732399b68252f1ab1586841ce7",
        "linkit",
    ),
    (
        "gcc-arm-none-eabi-4.8.3-2014q1-windows.tar.gz",
        "https://downloads.arduino.cc/gcc-arm-none-eabi-4.8.3-2014q1-windows.tar.gz",
        "fd8c111c861144f932728e00abd3f7d1107e186eb9cd6083a54c7236ea78b7c2",
        "toolchain",
    ),
]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument("--modern", action="store_true",
                        help="Also install GCC 13 for the explicit SDK-runtime build")
    selection.add_argument("--sdk-only", action="store_true",
                           help="Install SDK headers/libraries only, for host tests")
    options = parser.parse_args()
    if options.sdk_only:
        PACKAGES = PACKAGES[:1]
    if options.modern:
        # The GCC 4.8.3 archive above is still required on every host: the
        # gcc13-sdk-runtime build links its target C/C++ runtime, not its
        # host executables. Only the GCC 13 compiler and ctags are host-specific.
        if sys.platform == "win32":
            PACKAGES.append((
                "xpack-arm-none-eabi-gcc-13.3.1-1.1-win32-x64.zip",
                "https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/download/v13.3.1-1.1/xpack-arm-none-eabi-gcc-13.3.1-1.1-win32-x64.zip",
                "49cda1bf01215f3df0613972d21f9fec3eb79dca82506365e7da2ff74b921733",
                "modern-toolchain",
            ))
            PACKAGES.append((
                "ctags-5.8-arduino11-pm-i686-mingw32.zip",
                "https://downloads.arduino.cc/tools/ctags-5.8-arduino11-pm-i686-mingw32.zip",
                "106c9f074a3e2ec55bd8a461c1522bb4c90488275f061c3d51942862c99b8ba7",
                "ctags",
            ))
        elif sys.platform.startswith("linux"):
            PACKAGES.append((
                "xpack-arm-none-eabi-gcc-13.3.1-1.1-linux-x64.tar.gz",
                "https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/download/v13.3.1-1.1/xpack-arm-none-eabi-gcc-13.3.1-1.1-linux-x64.tar.gz",
                "006c89337eced277fdf4c1c3bf3aebe55c85e8d52cba8d412009717fb781b959",
                "modern-toolchain",
            ))
            PACKAGES.append((
                "ctags-5.8-arduino11-pm-x86_64-pc-linux-gnu.tar.bz2",
                "https://downloads.arduino.cc/tools/ctags-5.8-arduino11-pm-x86_64-pc-linux-gnu.tar.bz2",
                "62b514f3aaf37b5429ef703853bb46365fb91b4754c1916d085bf134004886e3",
                "ctags",
            ))
        else:
            raise SystemExit("--modern supports Windows x64 and Linux x86_64 hosts only")
    cache = WORK / "downloads"
    cache.mkdir(parents=True, exist_ok=True)
    for name, url, expected, directory in PACKAGES:
        archive = cache / name
        if not archive.exists():
            print("Downloading", name, flush=True)
            with urlopen(url, timeout=120) as response:
                archive.write_bytes(response.read())
        actual = hashlib.sha256(archive.read_bytes()).hexdigest()
        if actual != expected:
            raise SystemExit(f"Hash mismatch for {archive}: {actual}")
        if archive.suffix == ".zip":
            with zipfile.ZipFile(archive) as contents:
                contents.extractall(WORK / "vendor" / directory)
        else:
            with tarfile.open(archive) as contents:
                contents.extractall(WORK / "vendor" / directory, filter="data")
        print("Verified and extracted", name, flush=True)
    if not options.sdk_only:
        print("Verified GD25Q32-capable bootloader:", acquire_bootloader())
