# TPM Tool Test Script

This directory contains a reusable TPM functional test script for `tpm2-tools`.

## File

- `run_tpm_function_test.sh`: Runs a TPM smoke/regression suite and stores logs in `.tpm_test_work/logs/`.

## Covered Tests

- Capability query: `tpm2_getcap properties-fixed`, `tpm2_getcap commands`
- Random data: `tpm2_getrandom`
- PCR read: `tpm2_pcrread`
- Hash: `tpm2_hash`
- RSA key lifecycle: `createprimary -> create -> load -> rsaencrypt -> rsadecrypt`
- RSA sign/verify: `tpm2_sign`, `tpm2_verifysignature`
- AES encrypt/decrypt: `tpm2_encryptdecrypt`
- NV roundtrip: `nvdefine -> nvwrite -> nvread -> nvundefine`
- Persistent object roundtrip: `evictcontrol -> readpublic -> evictcontrol`

## Usage

```bash
cd pfr_tpm_development/tools/tpm_tool
chmod +x run_tpm_function_test.sh
./run_tpm_function_test.sh --sudo
```

## Optional Arguments

```bash
./run_tpm_function_test.sh --help
./run_tpm_function_test.sh --sudo --no-nv
./run_tpm_function_test.sh --sudo --no-persistent
./run_tpm_function_test.sh --sudo --tcti device:/dev/tpmrm0
```

## Notes

- If your TPM files are created as `root`, run the full script with `--sudo` to keep permissions consistent.
- NV and persistent handle tests modify TPM state temporarily, but the script cleans up after each run.
- If one functional item fails, its detailed output can be checked in `.tpm_test_work/logs/`.
