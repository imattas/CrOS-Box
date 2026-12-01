# Device models

These directories define ownership boundaries for reusable models. The current
implementation paths remain in `vmm/src` and `vmm/include` until migrated with
focused and full-suite tests. Board manifests select profiles; device models do
not guess board-specific register values.

The UDL protocol component is the first physically migrated family:
`devices/udl/` owns its source and focused test under `tests/component/`.
