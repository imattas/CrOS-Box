"""Original discovery consumes the configured CML owner, not PCI constant fixtures."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from trace_hatch_stolen import run
result=run(configured_owner=True)
assert result['cases_passed']==6
print('Original Hatch stolen discovery consumed six CML layouts and requested matching E820 reservations')
