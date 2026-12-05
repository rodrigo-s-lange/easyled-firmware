"""Run the set_runtime runtime-control validation target in QEMU, never opening a serial port."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", required=True, help="Path to qemu-system-xtensa")
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--timeout", type=int, default=60,
                        help="Maximum QEMU runtime in seconds (default: 60)")
    args = parser.parse_args()
    build = args.build.resolve()
    manifest = json.loads((build / "flasher_args.json").read_text(encoding="utf-8"))
    flash = build / "qemu-flash.bin"
    merge = [sys.executable, "-m", "esptool", "--chip", "esp32", "merge-bin",
             "--output", str(flash), "--pad-to-size", "4MB"]
    for offset, file in manifest["flash_files"].items():
        merge.extend([offset, str(build / file)])
    subprocess.run(merge, check=True)
    command = [args.qemu, "-nographic", "-machine", "esp32", "-nic", "none",
               "-drive", f"file={flash.as_posix()},if=mtd,format=raw", "-no-reboot"]
    # This QEMU build's own bin/ ships no DLLs of its own and needs
    # libiconv-2.dll; add Git's mingw64/bin (which has it) to THIS CHILD
    # PROCESS's own PATH only -- never the parent/session/global PATH, never
    # a DLL copy into the QEMU install tree.
    qemu_env = dict(os.environ)
    mingw64_bin = r"C:\Program Files\Git\mingw64\bin"
    if os.path.isdir(mingw64_bin):
        qemu_env["PATH"] = mingw64_bin + os.pathsep + qemu_env.get("PATH", "")
    try:
        result = subprocess.run(command, capture_output=True, timeout=args.timeout, env=qemu_env)
        output = result.stdout + result.stderr
        if result.returncode != 0:
            print(f"QEMU exited with code {result.returncode}; check runtime dependencies.", file=sys.stderr)
    except subprocess.TimeoutExpired as error:
        output = (error.stdout or b"") + (error.stderr or b"")
    transcript = output.decode("utf-8", errors="replace")
    (build / "qemu-validation.log").write_text(transcript, encoding="utf-8")
    print(transcript[-4000:])
    success = re.search(r"RUNTIME_CONTROL_VALIDATION checks=\d+ failures=0 RESULT=ALL_PASS",
                        transcript)
    fault = re.search(
        r"Guru Meditation|assert failed|FAILED check|RESULT=FAIL|task_wdt: Task watchdog",
        transcript,
    )
    return 0 if success and not fault else 1


if __name__ == "__main__":
    raise SystemExit(main())
