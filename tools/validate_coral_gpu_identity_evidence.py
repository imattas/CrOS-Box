"""Validate provenance and promotion gates for the Coral/Santa GPU candidate."""
import json
import re
import sys
from pathlib import Path
from urllib.parse import urlparse


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_BUNDLE = ROOT / 'docs' / 'coral-santa-gpu-identity-evidence.json'
COREBOOT_PIN = '950fc8169b25167d713580db5ab503174067f733'
COREBOOT_PATH = 'src/mainboard/google/reef/variants/coral/devicetree.cb'


def validate_evidence(evidence):
    """Check that evidence is provenance-backed and unresolved claims stay gated."""
    if evidence.get('schema_version') != 1:
        raise ValueError('Unsupported evidence schema version')
    sources = evidence.get('sources')
    if not isinstance(sources, list) or not sources:
        raise ValueError('Evidence must include source records')
    source_ids = set()
    for source in sources:
        source_id = source.get('id')
        if not source_id or source_id in source_ids:
            raise ValueError('Source IDs must be present and unique')
        source_ids.add(source_id)
        parsed = urlparse(source.get('url', ''))
        if parsed.scheme != 'https' or not parsed.netloc or not source.get('title') or not source.get('scope'):
            raise ValueError('Each source needs an HTTPS URL, title, and scope')
    coreboot = next((item for item in sources if item.get('id') == 'coral_coreboot_devicetree'), None)
    if (coreboot is None or COREBOOT_PIN not in coreboot['url'] or COREBOOT_PATH not in coreboot['url']):
        raise ValueError('Missing pinned coreboot commit and Coral device-tree reference')

    product = evidence.get('product', {})
    if (product.get('chromeos_codename') != 'Santa'
            or not {'CB311-8H', 'CB311-8HT'}.issubset(set(product.get('models', [])))
            or product.get('board') != 'coral'):
        raise ValueError('Evidence bundle must identify the named Santa product and Coral board')

    topology = evidence.get('platform_topology', {})
    if topology.get('gpu_function') != '00:02.0' or topology.get('soc_family') != 'Apollo Lake':
        raise ValueError('Expected source-recorded Coral Apollo Lake GPU function 00:02.0')
    if not set(topology.get('source_ids', [])).issubset(source_ids):
        raise ValueError('Topology references an unknown source')

    for candidate in evidence.get('conditional_cpu_gpu_ids', []):
        if not re.fullmatch(r'[0-9A-Fa-f]{4}:[0-9A-Fa-f]{4}', candidate.get('vendor_device_id', '')):
            raise ValueError('Conditional GPU IDs must use vendor:device notation')
        if not set(candidate.get('source_ids', [])).issubset(source_ids):
            raise ValueError('Conditional GPU ID references an unknown source')
        if not candidate.get('condition'):
            raise ValueError('Conditional GPU IDs need an explicit applicability condition')

    identity = evidence.get('gpu_pci_identity', {})
    if identity.get('status') != 'unresolved':
        raise ValueError('GPU identity cannot be promoted without product-specific evidence')
    if identity.get('vendor_device_id') is not None or identity.get('subsystem_vendor_device_id') is not None:
        raise ValueError('Refusing PCI identity without product-specific evidence')
    if identity.get('product_specific_source_id') is not None or identity.get('matching_board_readout_source_id') is not None:
        raise ValueError('Identity source fields are inconsistent with unresolved status')
    if not evidence.get('blockers'):
        raise ValueError('Unresolved identity must retain explicit evidence blockers')
    if evidence.get('profile_eligible') is not False or evidence.get('guest_boot_authorized') is not False:
        raise ValueError('Unresolved GPU identity cannot authorize a board profile or guest boot')

    return {
        'product': 'Santa (Acer CB311-8H / CB311-8HT)',
        'profile_eligible': False,
        'guest_boot_authorized': False,
        'gpu_pci_identity': 'unresolved',
        'recorded_sources': len(sources),
        'conditional_gpu_ids': len(evidence.get('conditional_cpu_gpu_ids', [])),
        'topology': 'Apollo Lake PCI function 00:02.0 (Coral-family source)',
        'blockers': evidence['blockers'],
    }


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    bundle = Path(argv[0]).resolve() if argv else DEFAULT_BUNDLE
    evidence = json.loads(bundle.read_text(encoding='utf-8'))
    print(json.dumps(validate_evidence(evidence), indent=2))


if __name__ == '__main__':
    main()
