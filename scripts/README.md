# Windows PowerShell scripts

Repository-wide build, regression, TPM, firmware-verification, and VM launch
scripts live here. Each script resolves the repository root from its own
location, so run them from the repository root or from another directory.

Run the complete native Windows suite from the repository root with:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-windows.ps1
```
