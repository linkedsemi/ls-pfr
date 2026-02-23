# PFR / TPM Development Project

## Overview

This repository hosts **Platform Firmware Resilience (PFR)** and **Trusted Platform Module (TPM)** related development for our embedded platform.  
It includes firmware source code, application examples and design documents used to build and validate secure boot and firmware protection features.

This project is intended to be used with **Zephyr RTOS** from a parent west workspace (e.g. `linkedsemi_zephyr_project`). Zephyr is no longer included as a submodule in this repository.

---

## Repository Structure

```text
pfr_tpm_development/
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

### 1. Clone the repository

```bash
git clone http://10.10.20.8:8000/sw/solutions/pfr_tpm_development.git
```

### 2. Build Environment Setup

Use a west workspace that already contains Zephyr (e.g. `linkedsemi_zephyr_project`). Clone or place this repository inside that workspace as needed, then refer to the parent project’s documentation for toolchain and west setup.

### 3. Build Example Application

From a west workspace that includes both Zephyr and this repo, you can build an example PFR or TPM application:

```bash
cd applications/pfr_app
west build -b <board_name> .
```

Replace `<board_name>` with your target platform identifier.

Output build binaries will be generated under:

> build/zephyr/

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
- Ensure all external dependencies (e.g. Zephyr from the parent workspace) remain under recognized open-source licenses.
- Respect internal and external IP boundaries.



| Item | Information |
|------|--------------|
| **Version** | v1.0 |
| **Last Updated** | 2026‑02‑11 |
| **Status** | Active Development |