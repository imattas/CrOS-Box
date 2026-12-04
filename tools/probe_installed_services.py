"""Collect live UI, Chrome and DRM diagnostics from an isolated normal-init boot."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time


ROOT = Path(__file__).resolve().parents[1]
RUN_SECONDS = 25
WRITABLE_INPUTS = {
    "--target": "installed.img",
    "--nvram": "installed.nvram",
    "--tpm-state": "installed.tpm-v2",
}
VALUE_OPTIONS = {*WRITABLE_INPUTS, "--kernel", "--append", "--run-seconds"}
COMMANDS = (
    "sleep 4; printf '\\n%s%s\\n' __CROS_SERVICES_ BEGIN__; "
    "date -u; cat /proc/uptime; id; "
    "/sbin/initctl status ui; /sbin/initctl status frecon; "
    "ls -ld /dev/dri /sys/class/drm; ls -l /dev/dri /sys/class/drm; "
    "for p in /sys/class/drm/card*-*/status; do "
    "[ -e \"$p\" ] || continue; printf '%s: ' \"$p\"; cat \"$p\"; done; "
    "for p in /var/log/upstart/ui.log /var/log/ui/ui.LATEST "
    "/var/log/chrome/chrome /var/log/chrome/chrome.PREVIOUS; do "
    "printf '\\n=== %s ===\\n' \"$p\"; ls -l \"$p\"; tail -n 100 \"$p\"; done; "
    "printf '\\n%s%s\\n' __CROS_SERVICES_ END__\n"
)


def copy_disk(source, destination):
    if os.name == "nt":
        # Keep holes in the 64 GiB installed image.
        result = subprocess.run([
            "robocopy.exe", str(source.parent), str(destination.parent),
            source.name, "/SPARSE:Y", "/J", "/R:0", "/W:0", "/NJH", "/NJS",
            "/NFL", "/NDL", "/NP",
        ], capture_output=True, text=True)
        if result.returncode >= 8:
            raise RuntimeError(f"Sparse image copy failed: {result.stdout}{result.stderr}")
        copied = destination.parent / source.name
        if copied != destination:
            copied.rename(destination)
    else:
        shutil.copyfile(source, destination)
    if destination.stat().st_size != source.stat().st_size:
        raise RuntimeError("Diagnostic copy size differs from the installed image")


def isolated_command(command, directory):
    """Clone every writable attachment of the supported installed-boot command."""
    if (not isinstance(command, list) or not command
            or not all(isinstance(arg, str) for arg in command)
            or (ROOT / command[0]).resolve() != ROOT / "build/cros-box.exe"):
        raise ValueError("Expected a recorded native CrOS-Box boot command")
    options = {}
    args = iter(command[1:])
    for option in args:
        if option in options or option not in VALUE_OPTIONS | {"--tpm-os-handoff"}:
            raise ValueError(f"Unsupported or duplicate boot option: {option}")
        options[option] = next(args, "") if option in VALUE_OPTIONS else None
    if not all(options.get(option) for option in VALUE_OPTIONS):
        raise ValueError("Expected installed kernel, target, NVRAM, existing TPM and boot arguments")
    kernel_args = options["--append"].split()
    if ("init=/sbin/init" not in kernel_args or "root=/dev/dm-0" not in kernel_args
            or not any(arg.startswith("root_hexdigest=") for arg in kernel_args)
            or any(arg.startswith("rdinit=") for arg in kernel_args)):
        raise ValueError("Expected the original normal-init dm-verity boot arguments")

    for option in [*WRITABLE_INPUTS, "--kernel"]:
        source = (ROOT / options[option]).resolve(strict=True)
        if not source.is_file():
            raise ValueError(f"Expected a regular VM input file: {source}")
        options[option] = str(source)
    for option, name in WRITABLE_INPUTS.items():
        destination = directory / name
        source = Path(options[option])
        if option == "--target":
            copy_disk(source, destination)
        else:
            shutil.copyfile(source, destination)
        options[option] = str(destination)

    options["--run-seconds"] = str(RUN_SECONDS)
    isolated = [str(ROOT / "build/cros-box.exe")]
    for option, value in options.items():
        isolated.append(option)
        if value is not None:
            isolated.append(value)
    return [*isolated, "--serial-stdin"]


def completed(data):
    lines = data.replace(b"\r", b"").split(b"\n")
    begin = b"__CROS_SERVICES_BEGIN__"
    return begin in lines and b"__CROS_SERVICES_END__" in lines[lines.index(begin) + 1:]


def capture(command, log):
    with log.open("xb") as output, subprocess.Popen(
        command, cwd=ROOT, stdin=subprocess.PIPE, stdout=output, stderr=subprocess.STDOUT,
    ) as process:
        def wait(marker, seconds):
            deadline = time.monotonic() + seconds
            while time.monotonic() < deadline:
                if marker in log.read_bytes():
                    return True
                if process.poll() is not None:
                    break
                time.sleep(.1)
            return False

        try:
            if not wait(b"localhost login:", 15):
                raise RuntimeError(f"No stock serial login prompt: {log}")
            process.stdin.write(b"chronos\n")
            process.stdin.flush()
            if not wait(b"chronos@", 5):
                raise RuntimeError(f"Stock chronos login did not succeed: {log}")
            process.stdin.write(COMMANDS.encode("ascii"))
            process.stdin.flush()
            if process.wait(timeout=RUN_SECONDS + 5):
                raise RuntimeError(f"VM exited with status {process.returncode}: {log}")
        finally:
            if process.poll() is None:
                process.kill()
    if not completed(log.read_bytes()):
        raise RuntimeError(f"Incomplete diagnostic command output: {log}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--boot-command", type=Path, default=ROOT / "logs/installed-tpm-command.json",
                        help="command JSON produced by tools/boot_installed_tpm.py")
    parser.add_argument("--log-prefix", type=Path, help="prefix for new .log and -command.json files")
    args = parser.parse_args()
    command = json.loads(args.boot_command.read_text(encoding="utf-8"))
    prefix = args.log_prefix or ROOT / "logs" / f"installed-service-probe-{time.time_ns()}"
    log = Path(f"{prefix}.log")
    record = Path(f"{prefix}-command.json")
    with tempfile.TemporaryDirectory(prefix="cros-box-service-probe-") as private:
        isolated = isolated_command(command, Path(private))
        with record.open("x", encoding="utf-8") as output:
            json.dump(isolated, output, indent=2)
            output.write("\n")
        capture(isolated, log)
    print(log)


if __name__ == "__main__":
    main()
