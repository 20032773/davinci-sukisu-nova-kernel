# Xiaomi Mi 9T / Redmi K20 (`davinci`) Stage 6 Optimization & SukiSU-Nova Sync Design Spec

- **Date**: 2026-11-26
- **Target Repository**: `20032773/davinci-sukisu-nova-kernel` (`main` branch)
- **Target Device**: Xiaomi Mi 9T / Redmi K20 (`davinci`, Snapdragon 730 / `sm6150`, Kryo 470, Adreno 618)
- **Target OS**: LineageOS 23.2 (Android 16)
- **Hard Constraints**:
  - **Zero Overclocking**: Stock CPU, GPU, DDR, and display clocks/voltages/thermals strictly preserved.
  - **AZenith Harmony**: Keep GPU `idle_timer` and UFS I/O scheduler unlocked for `AZenith` dynamic profile control; keep `/sys/module/workqueue/parameters/power_efficient` writable (`0644`).
  - **100% Stability**: Preserve `CONFIG_AUDIT`, `CONFIG_FTRACE`, `CONFIG_KALLSYMS`, `CONFIG_KALLSYMS_ALL`, `CONFIG_MEMCG`, `CONFIG_PSI`, and 4.14 KPM compatibility.

---

## 1. SukiSU-Nova Upstream Forgejo `builtin` Sync + 4.14 KPM Retention
- SukiSU-Nova migrated active development from GitHub to `https://git.zako.shirkneko.top:20004/shirkneko/SukiSU` (`builtin` branch at `adf6e86d5522`).
- Update `minatok20/build.sh` to clone SukiSU-Nova directly from the upstream Forgejo `builtin` branch, with automatic fallback to `https://github.com/SukiSU-Nova/SukiSU-Nova.git` if the Forgejo mirror is unreachable from CI.
- Retain our 3 Linux 4.14 compatibility patches (`<linux/static_call.h>` removal, `ksu_access_ok` in `kpm.c`, and `task_struct->thread_pid` in `super_access.c`) so `CONFIG_KPM=y` continues working on 4.14.

## 2. ARMv8.2 Hardware Crypto & CRC32 Acceleration
- Enable hardware-accelerated instructions supported natively by Kryo 470 (Cortex-A76/A55) in `arch/arm64/configs/vendor/minatok20_stage3.config`:
  - `CONFIG_CRYPTO_CRC32_ARM64_CE=y` (Hardware `crc32x`/`crc32cx` instructions for F2FS, EXT4, ZRAM, and networking)
  - `CONFIG_CRYPTO_CHACHA20_NEON=y` (ARM64 NEON SIMD ChaCha20 for WireGuard & TLS)
  - `CONFIG_CRYPTO_AES_ARM64_BS=y` (Bit-sliced NEON AES)

## 3. Qualcomm `-perf` Debug, Event-Log & Simulator Debloat
- Disable unnecessary Qualcomm debug logging and hardware simulator drivers left enabled in `sdmsteppe-perf_defconfig`:
  - `# CONFIG_DRM_MSM_REGISTER_LOGGING is not set`
  - `# CONFIG_DRM_SDE_EVTLOG_DEBUG is not set` (Eliminates per-VSync spinlock/event-log recording in SDE)
  - `# CONFIG_MSM_SDE_ROTATOR_EVTLOG_DEBUG is not set`
  - `# CONFIG_SPMI_SIMULATOR is not set`
  - `# CONFIG_PM8150_PMIC_SIMULATOR is not set`
  - `# CONFIG_PM8150B_PMIC_SIMULATOR is not set`
  - `# CONFIG_PM8150L_PMIC_SIMULATOR is not set`
  - `# CONFIG_ESOC_MDM_DBG_ENG is not set`
  - `# CONFIG_USB_EHSET_TEST_FIXTURE is not set`
  - `# CONFIG_USB_LINK_LAYER_TEST is not set`
  - `# CONFIG_SCHEDSTATS is not set`

## 4. Clean SMB5 Charger `input_suspend` Stack Dump (`AZenith` Bypass Charging)
- Remove the stray debug `dump_stack();` call in `smblib_set_prop_input_suspend()` (`drivers/power/supply/qcom/smb5-lib.c`) so `AZenith` bypass-charging / charging-limit toggles do not spam fake stack traces into `dmesg`.

## 5. Ultimate Kernel Stealth Completion
1. **KernelSU `dmesg` Silence (`no_printk`)**:
   - In `minatok20/build.sh`, when `CONFIG_KSU_DEBUG` is off, patch `KernelSU/kernel/include/klog.h` to route `pr_info`, `pr_warn`, `pr_warn_once`, `pr_alert`, and `pr_err` to `no_printk(...)` so KernelSU leaves zero `KernelSU:` / IOCTL table lines in `dmesg` while preserving full compiler format/argument checking.
2. **SUSFS SELinux AVC Audit Log Spoofing (`security/selinux/avc.c` & `fs/susfs.c`)**:
   - Wire `susfs_is_avc_log_spoofing_enabled` in `avc_dump_query()` (`security/selinux/avc.c`) to spoof `susfs_ksu_sid` as `u:r:priv_app:s0:c512,c768` (`susfs_priv_app_sid`), fixing upstream's `kfree(scontext)` leak on the spoofed branch.
   - Default `susfs_is_avc_log_spoofing_enabled` to `DEFINE_STATIC_KEY_TRUE` in `fs/susfs.c` so AVC log spoofing is active from boot.
3. **Mountless VFS `/system/etc/hosts` Redirect (`fs/open.c` & `fs/proc/base.c`)**:
   - In `do_sys_open()` (`fs/open.c`), when a non-KSU process opens `/system/etc/hosts` read-only (`O_RDONLY` without `O_CREAT`) and `/data/adb/hosts` exists, seamlessly open `/data/adb/hosts` under `override_creds(ksu_cred)` without needing OverlayFS mounts or syscall table tampering.
   - In `do_proc_readlink()` (`fs/proc/base.c`), spoof `/proc/<pid>/fd/<n>` readlink of `/data/adb/hosts` back to `/system/etc/hosts` for umounted app processes so fd inspection cannot detect `/data/adb/hosts`.
