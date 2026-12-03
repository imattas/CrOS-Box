"""Read-only audit of how official recovery images can load graphics drivers.

Combines the existing KERN-A/initramfs inventory with targeted ROOT-A module,
udev, and ChromeOS early-trigger metadata. This reports packaging and trigger
rules only; it does not claim that a driver actually loads during guest boot.
"""
import argparse
import hashlib
import json
import re
import stat
from pathlib import Path
from urllib.parse import urlparse

from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream
from inspect_installed import gpt

INTERESTING = ("virtio_gpu", "virtio-gpu", "i915", "amdgpu", "radeon", "udl")
DRIVER_NAMES = ("virtio_gpu", "i915", "amdgpu", "radeon", "udl")
TARGET_FILES = (
    "/etc/init/udev-trigger-early.conf",
    "/etc/init/udev-trigger.conf",
    "/etc/init/failsafe.conf",
    "/etc/init/failsafe-delay.conf",
    "/lib/udev/rules.d/80-drivers.rules",
)


def read_root_files(image_path):
    """Read only small, named metadata files from ROOT-A."""
    result = {"files": {}, "modules_alias_matches": [], "modules_dep_matches": []}
    with image_path.open("rb") as stream:
        parts = gpt(stream, image_path.stat().st_size, 1)
        root = next(part for part in parts if part["name"] == "ROOT-A")
        fs = ExtFS(RangeStream(stream, root["start"] * 512, root["sectors"] * 512))

        def get(path):
            try:
                node = fs.get(path.lstrip("/"))
            except FileNotFoundError:
                return None
            if node is None or node.filetype != stat.S_IFREG:
                return None
            return node.open().read()

        for path in TARGET_FILES:
            raw = get(path)
            if raw is not None:
                result["files"][path] = raw.decode("utf-8", errors="replace")

        # Keep the evidence small and relevant while preserving each literal
        # alias/dependency line from the image.
        for prefix, key in (("modules.alias", "modules_alias_matches"),
                            ("modules.dep", "modules_dep_matches")):
            base = fs.get("lib/modules")
            if base is None or base.filetype != stat.S_IFDIR:
                continue
            for version in base.iterdir():
                if version.filetype != stat.S_IFDIR or version.filename in (".", ".."):
                    continue
                raw = get(f"/lib/modules/{version.filename}/{prefix}")
                if raw is None:
                    continue
                for line in raw.decode("utf-8", errors="replace").splitlines():
                    low = line.lower()
                    if any(name in low for name in INTERESTING):
                        result[key].append({"kernel_release": version.filename, "line": line})
    return result


def extract_trigger_commands(text):
    """Return literal udevadm trigger commands, joining shell continuations."""
    commands = []
    pending = None
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if pending is None and not line.startswith("udevadm trigger"):
            continue
        continued = line.endswith("\\")
        line = line[:-1].rstrip() if continued else line
        if pending is None:
            pending = line
        else:
            pending += " " + line
        if not continued:
            commands.append(pending)
            pending = None
    if pending is not None:
        commands.append(pending)
    return commands


def classify(graphics, initramfs, root):
    initrd_status = initramfs.get("status", "missing inventory")
    early_modules = initramfs.get("gpu_module_paths", [])
    root_modules = graphics.get("root_a_graphics_module_paths", [])
    builtins = graphics.get("root_a_builtin_graphics_drivers", [])
    initrd_known = initrd_status == "archive found"
    driver_availability = {}
    for driver in DRIVER_NAMES:
        needle = driver.replace("_", "[-_]")
        pattern = re.compile(needle, re.I)
        initrd_matches = [path for path in early_modules if pattern.search(path)]
        builtin_matches = [entry for entry in builtins if pattern.search(entry)]
        root_matches = [path for path in root_modules if pattern.search(path)]
        if initrd_matches:
            state = "module present in embedded initramfs"
        elif builtin_matches:
            state = "listed in ROOT-A modules.builtin (compiled into the paired kernel)"
        elif root_matches:
            state = "module packaged in ROOT-A only"
        elif initrd_known:
            state = "not found in embedded initramfs or ROOT-A graphics module lists"
        else:
            state = "early and ROOT-A availability not proven"
        driver_availability[driver] = {
            "state": state,
            "initramfs_paths": initrd_matches,
            "built_in_metadata": builtin_matches,
            "root_a_module_paths": root_matches,
        }

    if not initrd_known:
        early = "embedded initramfs unavailable in static inventory"
    elif early_modules:
        early = "one or more GPU modules are packaged in the embedded initramfs"
    else:
        early = "no separate GPU module found in the embedded initramfs"

    files = root.get("files", {})
    early_trigger_commands = extract_trigger_commands(
        files.get("/etc/init/udev-trigger-early.conf", "")
    )
    general_trigger_commands = extract_trigger_commands(
        files.get("/etc/init/udev-trigger.conf", "")
    )
    failsafe = files.get("/etc/init/failsafe.conf", "").splitlines()
    failsafe_delay = files.get("/etc/init/failsafe-delay.conf", "").splitlines()
    failsafe_ordering = {
        "failsafe_job_start_lines": [line.strip() for line in failsafe
                                     if line.strip().startswith("start on")],
        "failsafe_comments_about_login_order": [line.strip() for line in failsafe
                                                  if line.lstrip().startswith("#")
                                                  and ("login screen" in line.lower()
                                                       or "delayed" in line.lower())],
        "failsafe_delay_directives": [line.strip() for line in failsafe_delay
                                      if line.strip().startswith(("start on", "stop on", "exec "))],
        "general_udev_trigger_start_line": [line.strip() for line in files.get(
            "/etc/init/udev-trigger.conf", "").splitlines()
            if line.strip().startswith("start on")],
    }
    return {
        "early_driver_availability": early,
        "per_driver_availability": driver_availability,
        "root_a_module_paths": root_modules,
        "root_a_builtin_metadata": builtins,
        "early_udev_trigger_commands": early_trigger_commands,
        "general_udev_trigger_commands": general_trigger_commands,
        "failsafe_udev_ordering_evidence": failsafe_ordering,
        "renderer_driver_files": graphics.get("root_a_renderer_driver_files", []),
        "renderer_stack_presence_does_not_prove_gpu_generation_compatibility": True,
    }


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--image-root", default="images/all-board-recoveries")
    parser.add_argument("--graphics-index", default="docs/all-board-graphics-index.json")
    parser.add_argument("--initramfs-index", default="docs/all-board-initramfs-index.json")
    parser.add_argument("--output", default="docs/all-board-driver-loading-index.json")
    args = parser.parse_args()

    graphics_rows = json.loads(Path(args.graphics_index).read_text(encoding="utf-8"))["boards"]
    initramfs_rows = json.loads(Path(args.initramfs_index).read_text(encoding="utf-8"))["images"]
    init_by_hash = {row.get("image_sha256"): row for row in initramfs_rows}
    image_root = Path(args.image_root)
    output = {
        "scope": "Read-only join of official recovery KERN-A initramfs and ROOT-A driver-loading metadata",
        "limitations": [
            "Udev rules show configured triggers, not proof that a device matched or a module loaded.",
            "ROOT-A modules are not available before ROOT-A is mounted unless another early mechanism loads them.",
            "Renderer filenames do not prove compatibility with a particular GPU generation or ChromeOS session.",
            "No guest boot, device-model behavior, or graphical-login result is inferred by this inventory.",
        ],
        "board_count": len(graphics_rows),
        "boards": [],
    }

    for row in graphics_rows:
        name = Path(urlparse(row["recovery_url"]).path).name
        image_path = image_root / row["board"] / name.removesuffix(".zip")
        if not image_path.is_file():
            expected = row.get("recovery_image_sha256")
            for candidate in image_root.parent.rglob(name.removesuffix(".zip")):
                digest = hashlib.sha256()
                with candidate.open("rb") as stream:
                    for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                        digest.update(chunk)
                if digest.hexdigest() == expected:
                    image_path = candidate
                    break
        initrd = init_by_hash.get(row.get("recovery_image_sha256"), {})
        item = {
            "board": row["board"],
            "platform_version": row.get("platform_version"),
            "image_sha256": row.get("recovery_image_sha256"),
            "kernel_sha256": row.get("extracted_kernel_sha256"),
            "image_path": str(image_path),
            "image_present": image_path.is_file(),
            "initramfs_status": initrd.get("status", "no matching initramfs record"),
            "initramfs_gpu_module_paths": initrd.get("gpu_module_paths", []),
            "root_a_module_paths": row.get("root_a_graphics_module_paths", []),
            "root_a_builtin_graphics_metadata": row.get("root_a_builtin_graphics_drivers", []),
            "renderer_driver_files": row.get("root_a_renderer_driver_files", []),
            "root_a_loading_metadata": {},
        }
        if item["image_present"]:
            item["root_a_loading_metadata"] = read_root_files(image_path)
        item["assessment"] = classify(row, initrd, item["root_a_loading_metadata"])
        output["boards"].append(item)
        print(f"{row['board']}: {'scanned' if item['image_present'] else 'image missing'}", flush=True)

    target = Path(args.output)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(json.dumps(output, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
