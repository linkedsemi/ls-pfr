# PFR / TPM Development Project

## Overview

This repository hosts **Platform Firmware Resilience (PFR)** and **Trusted Platform Module (TPM)** related development for our embedded platform.  
It includes firmware source code, application examples and design documents used to build and validate secure boot and firmware protection features.

The project is based on **Zephyr RTOS** (`linkedsedmi` branch) integrated as a git submodule.

---

## Repository Structure

```text
pfr_tpm_development/
│
├── zephyr/                # Zephyr RTOS (submodule, branch: linkedsedmi)
│
├── modules/               # PFR / TPM custom modules and source
│   ├── pfr/
│   └── tpm/
│
├── applications/          # Example or reference applications
│   ├── pfr_app/
│   └── tpm_app/
│
├── tools/                 # Build scripts / utilities
│
├── docs/                  # Design notes, use guides, release info
│
└── README.md              # Project description and usage info
```

## Getting Started

### 1️. Clone the repository (with submodule)

```bash
git clone --recursive http://10.10.20.8:8000/sw/solutions/pfr_tpm_development.git
```

If already cloned without `--recursive`, initialize the Zephyr submodule manually:

```bash
git submodule update --init --recursive
```

This will automatically fetch Zephyr RTOS (branch: linkedsemi) into /zephyr.

### 2. Build Environment Setup

Please refer to the internal `Getting Started` document for detailed environment setup instructions.

### 3. Build Example Application

You can build an example PFR or TPM application with Zephyr build system:

```bash
cd applications/pfr_app
west build -b <board_name> .
```

Replace `<board_name>` with your target platform identifier.

Output build binaries will be generated under:

> build/zephyr/

## Submodule Management

This repository uses Zephyr RTOS (branch: linkedsemi) as a submodule.
All development relies on this base code.

### Update Zephyr Submodule to Latest Commit

To synchronize with the latest code in Zephyr’s linkedsemi branch:

```bash
git submodule update --remote --merge
git add zephyr
git commit -m "Update Zephyr submodule to latest linkedsemi"
git push
```

Check Submodule Status

```bash
git submodule status
```

## Development Workflow

### 1. Create Feature Branch

```bash
git checkout -b feature/<feature_name>
```

### 2. Make Changes
Add/update source code, documentation, or build scripts.

### 3. Commit and Push

```bash
git add .
git commit -m "Implement <feature_name>"
git push origin feature/<feature_name>
```

### 4. Submit Merge Request (MR)

Use GitLab interface to create MR for review and merge.

## Documentation and Standards

All design notes, usage guides, and release information are placed under `/docs`.
Recommended doc structure:

``` text
docs/
│
├── design/
│   └── architecture.md
├── application/
│   └── pfr_usage_guide.md
├── release/
│   └── changelog_v1.0.md
└── build/
    └── build_process.md

```

Please keep documentation clear and versioned alongside your firmware updates.

## Branch Naming Convention

| Type        | Pattern                | Example                     |
|--------------|------------------------|------------------------------|
| Main         | `main`                 | `main`                       |
| Development  | `develop`              | `develop`                    |
| Feature      | `feature/<short_name>` | `feature/tpm_encrypt_support` |
| Fix          | `fix/<short_name>`     | `fix/pfr_config_error`        |
| Release      | `release/v<version>`   | `release/v1.0`                |


## License & Compliance

This repository follows company internal development compliance requirements.

- Do not upload or include third-party confidential code.
- Ensure all external dependencies (including Zephyr) remain under recognized open-source licenses.
- Respect internal and external IP boundaries.



| Item | Information |
|------|--------------|
| **Version** | v1.0 |
| **Last Updated** | 2026‑02‑11 |
| **Status** | Active Development |