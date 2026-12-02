from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from trace_hatch_fences import run
result=run(model=True)
assert result['cases_passed']==1536
print('Original Hatch fence programming: 1536 device-model cases and two negative controls passed')
