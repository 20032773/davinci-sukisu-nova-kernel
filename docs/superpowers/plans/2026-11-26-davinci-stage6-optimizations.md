# Xiaomi Mi 9T / Redmi K20 (`davinci`) Stage 6 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Sync SukiSU-Nova to upstream Forgejo `builtin` (keeping 4.14 KPM), enable ARMv8.2 CRC32/NEON crypto acceleration, strip Qualcomm SDE/simulator debug bloat, remove `smb5-lib.c` `dump_stack()`, and complete KernelSU/SUSFS stealth (`klog.h` `no_printk`, `avc.c` spoofing on by default, and VFS mountless `/system/etc/hosts` redirect).

**Architecture:** Clean config fragment additions in `minatok20_stage3.config`, Forgejo-primary + GitHub-fallback clone & `klog.h` silence patch in `minatok20/build.sh`, and surgical C edits in `drivers/power/supply/qcom/smb5-lib.c`, `security/selinux/avc.c`, `fs/susfs.c`, `fs/open.c`, and `fs/proc/base.c`.

**Tech Stack:** Linux 4.14.357 (`sm6150`), Clang r563880c, GitHub Actions CI + AnyKernel3.

---

### Task 1: SukiSU-Nova Upstream Forgejo Sync & `dmesg` Silence (`minatok20/build.sh`)
- [x] Update `minatok20/build.sh` to clone `https://git.zako.shirkneko.top:20004/shirkneko/SukiSU.git` (`$KSU_REF`, default `builtin`) with automatic fallback to `https://github.com/SukiSU-Nova/SukiSU-Nova.git`, wire `drivers/kernelsu` symlink + Makefile/Kconfig, keep the 3 Linux 4.14 KPM compat `sed` fixes, and patch `KernelSU/kernel/include/klog.h` to use `no_printk` when `!CONFIG_KSU_DEBUG`.

### Task 2: ARMv8.2 Crypto Acceleration & Qualcomm Debug/Simulator Debloat (`minatok20_stage3.config`)
- [x] Enable `CONFIG_CRYPTO_CRC32_ARM64_CE=y`, `CONFIG_CRYPTO_CHACHA20_NEON=y`, `CONFIG_CRYPTO_AES_ARM64_BS=y`.
- [x] Disable `CONFIG_DRM_MSM_REGISTER_LOGGING`, `CONFIG_DRM_SDE_EVTLOG_DEBUG`, `CONFIG_MSM_SDE_ROTATOR_EVTLOG_DEBUG`, `CONFIG_SPMI_SIMULATOR`, `CONFIG_PM8150_PMIC_SIMULATOR`, `CONFIG_PM8150B_PMIC_SIMULATOR`, `CONFIG_PM8150L_PMIC_SIMULATOR`, `CONFIG_ESOC_MDM_DBG_ENG`, `CONFIG_USB_EHSET_TEST_FIXTURE`, `CONFIG_USB_LINK_LAYER_TEST`, and `CONFIG_SCHEDSTATS`.

### Task 3: SMB5 Charger `dump_stack()` Removal (`drivers/power/supply/qcom/smb5-lib.c`)
- [x] Remove `dump_stack();` in `smblib_set_prop_input_suspend()`.

### Task 4: SUSFS AVC Audit Log Spoofing & VFS Mountless Hosts Redirect
- [x] Hook `avc_dump_query()` in `security/selinux/avc.c` (with `kfree(scontext)` fix) and set `DEFINE_STATIC_KEY_TRUE(susfs_is_avc_log_spoofing_enabled)` in `fs/susfs.c`.
- [x] Add VFS read-only `/system/etc/hosts` -> `/data/adb/hosts` redirect in `fs/open.c` (`do_sys_open`) and `/proc/<pid>/fd` readlink spoofing in `fs/proc/base.c` (`do_proc_readlink`).

### Task 5: Cloud Build, Verification & Artifact Download
- [ ] Copy spec & plan into `repo/docs/superpowers/`, commit & push to `20032773/davinci-sukisu-nova-kernel` (`main`), trigger & watch GitHub Actions build, verify `.config` & zero errors, and download the flashable ZIP.
