"""Reject output aliases before tools truncate VM inputs or each other's output."""
from pathlib import Path

def validate_outputs(outputs, inputs):
    checked = [Path(p) for p in inputs]
    for item in outputs:
        output = Path(item)
        for other in checked:
            if output.resolve() == other.resolve() or (
                output.exists() and other.exists() and output.samefile(other)
            ):
                raise ValueError(f'Output aliases an input or another output: {output}')
        checked.append(output)
