import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def test_matrix_is_explicit_and_non_promotional():
    matrix = json.loads((ROOT / "docs" / "gpu-capability-matrix.json").read_text())
    assert matrix["schema"] == 1
    profiles = {p["name"]: p for p in matrix["profiles"]}
    assert set(profiles) == {
        "eve-virtio-2d", "eve-kbl-i915", "cml-i915", "gumboz-amdgpu", "udl-evdi"
    }
    assert all(p["functional_desktop"] is False for p in profiles.values())
    assert profiles["eve-virtio-2d"]["guest_integration"] == "late-module-headless"
    assert profiles["gumboz-amdgpu"]["guest_integration"] == "strap-stop"
    assert profiles["udl-evdi"]["guest_integration"] == "no-usb-controller"


if __name__ == "__main__":
    test_matrix_is_explicit_and_non_promotional()
    print("GPU capability matrix profile boundaries passed")
