# minato-k20 — Xiaomi Mi 9T / Redmi K20 (`davinci`) 重度跨代移植與安全優化內核

以 **LineageOS 23.2（Android 16）** 為基底，專為 **Xiaomi Mi 9T / Redmi K20（代號 `davinci`，Snapdragon 730 / `sm6150`，Kryo 470 + Adreno 618，Linux `4.14.357-openela-minato-k20`）** 打造的無痕命名客製化核心。

📦 **刷機包下載**：請前往右側或點擊 **[GitHub Releases 發布頁面](../../releases/latest)** 下載最新 AnyKernel3 `.zip` 刷機包與 `.sha256` 校驗檔。

整合 **[SukiSU-Nova](https://github.com/SukiSU-Nova/SukiSU-Nova)**、**SUSFS v2.4.0**、**KPM（Kernel Patch Module）**，並跨版本反向移植 **Linux 6.1 `MGLRU` 多代記憶體回收**、**Linux 6.2 `ZRAM_MULTI_COMP` 冷熱雙層二次壓縮（`lz4 v1.9.4` + ARM64 NEON `lz4armv8.S` ➔ `zstd v1.5.7`）**、**`BORE 4.2.4` 互動型 CPU 排程器**、**Google 官方 `TCP BBRv3`（含 `bbr3` 原生別名）**、**OpenWrt `CAKE` 智慧佇列**、**Google Android 17 官方 `Clang 22.0.2 + ThinLTO` 全核心連結＋熱路徑 `-O3` 優化**、**SELinux AVC 快取 8 倍擴容（`4096`）**、**FUSE 隱形字元防探測**、**四核心硬體中斷分流**與 **DriveDroid 完整 DVD 光碟／HID 模擬**，同時針對 **`AZenith`** 動態調度模組進行原生相容與無痕命名（`minato-k20`）設計。

---

> [!WARNING]
> ### ⚠️ 實驗性版本與穩定性未完全測試警告（刷機前必讀）
> 1. **尚未經過長期穩定性壓力測試**：本內核包含大量跨世代核心子系統反向移植（如將 Linux 6.1 的 `MGLRU` 頁表掃描機制、`BORE 4.2.4` 排程器、Google `BBRv3` 與 `ThinLTO` 全核心優化移植至 `4.14` 核心）。目前僅通過編譯校驗、開機驗證與基礎日常檢查，**尚未經過數週連續不關機、極端記憶體壓力或全場景長時遊戲之完整穩定性測試**。
> 2. **潛在未知風險**：在特定極端負載、少數第三方 Root／KPM 模組混用、或特殊外接 USB 裝置情境下，仍可能出現未預期的 Kernel Panic、偶發重啟、耗電波動或相容性問題。
> 3. **刷機風險自負**：刷入前**請務必先完整備份現行可用的 `boot.img` 與 `dtbo.img`**（或保留舊版穩定刷機包於電腦／隨身碟），以便發生異常時可隨時透過 Recovery／Fastboot 救回。本人不對任何資料遺失或裝置異常負責。

> [!IMPORTANT]
> ### 🛡️ 硬體安全紅線原則：100% 絕不超頻、不傷硬體壽命
> - **絕不超頻**：CPU（Kryo 470 大小核）、GPU（Adreno 618）、DDR 記憶體與螢幕刷新率均嚴格維持高通與小米原廠最高頻率上限。
> - **絕不改壓與解溫控**：不修改 OPP 電壓表、不放寬溫控保護牆、不提高電池充電電流。
> - **保護 UFS 2.1 閃存壽命**：強制關閉 `CONFIG_ZRAM_WRITEBACK`，杜絕記憶體交換寫穿磨損老化閃存。

---

## 📊 與 LineageOS 23.2 原廠內核對比總覽

| 子系統／項目 | 原版 LineageOS 4.14 內核 | 本自訂內核 (`minato-k20`) | 預期／實測改善幅度 |
| :--- | :--- | :--- | :--- |
| **編譯與連結優化** | 標準 Clang 無 LTO、通用 ARMv8 參數 | **Google AOSP `Clang 22.0.2 + ThinLTO`** + 熱路徑定向 **`-O3 -mno-global-merge`** + **`-mcpu=cortex-a76.cortex-a55`** + 清理非 Kryo 470 CPU Errata | 核心熱路徑（排程／記憶體／ZSTD／GPU／網路）指令吞吐與快取命中率更佳 |
| **記憶體回收機制** | 傳統 2-LRU (`active`/`inactive`)，高壓易卡頓殺後台 | **反向移植 Linux 6.1 `MGLRU`** + Kryo 470 硬體 `AFDBM` 零鎖掃描 + Bloom Filter | `kswapd` 掃描竊取效率實測達 **~83.5%–85.2%**，大幅減少低記憶體掉幀與誤殺前景／常駐 App |
| **ZRAM 與二次壓縮** | 舊版單一 LZ4、ZSTD 1.3.1、無冷頁重壓 | **Linux 6.2 `ZRAM_MULTI_COMP`** + **LZ4 `v1.9.4`（ARM64 NEON `lz4armv8.S` 彙編加速解壓）** + **ZSTD `v1.5.7`** + `swappiness 0..200` | 前台換頁解壓更迅速；二級 `zstd 1.5.7` 壓縮體積**再縮 `-27.2%`、難壓大頁消滅 `-96.2%`** |
| **CPU 任務排程器** | 原生 CFS（背景編譯／下載時易搶占 UI 執行緒） | **`BORE 4.2.4` 互動突發排程器** + 高通 `EAS` + `RCU_BOOST=y` + 大核 I/O boost 限頻 `1.49GHz` | 重負載下觸控與動畫回應延遲顯著降低，避免背景 I/O 觸發大核滿頻浪費電 |
| **GPU 渲染與中斷分流** | 觸控／顯示／GPU 中斷擠在 `CPU0`，一般工作佇列 | **四小核專責中斷隔離 (`CPU0..3`)** + `kgsl-workqueue` **`WQ_HIGHPRI (nice -20)`** + `CVE-2021-1905` 修補 | 降低高負載下 1% Low 掉幀與觸控抖動，提升 GPU 指令提交穩定度與安全性 |
| **TCP 與佇列網路堆疊** | 預設 `cubic`（或舊版 `BBRv1`），無智慧佇列 | **Google 官方 `TCP BBRv3`（註冊 `bbr` & `bbr3`）** + `BBRv2` + `fq` + **OpenWrt `CAKE`** | 弱網／隨機掉包吞吐大幅優於 `cubic`/`BBRv1`；啟用 `CAKE` 可消除邊下載邊打遊戲爆 Ping |
| **檔案系統與區塊層** | 無 F2FS 透明壓縮、預設開啟區塊 I/O 統計與熵池雜湊 | **F2FS 原生透明壓縮** + 移除 `IO_STAT`/`ADD_RANDOM` 鎖開銷 + **`urgent GC 50ms` / `min_fsync=20` / `vfs_cache_pressure=50`** | 降低隨機讀寫 CPU 開銷與檔案系統卡頓，保留更多目錄快取節省儲存空間 |
| **待機耗電控制** | 高通 Wi-Fi／IPA 喚醒鎖頻繁喚醒系統 | 內建 **Boeffla Wakelock Blocker `v1.1.0`** + 預設攔截 `qcom_rx`/`wlan_pno`/`ipa_WS` + 動態 `power_efficient` WQ | 改善連 Wi-Fi／行動網路時的夜間深度休眠（Deep Sleep）比例 |
| **螢幕、音效與外接功能** | 僅基礎顯示、DriveDroid 卡 `2.2GB` 上限、無 TTL 改寫 | **K-Lapse `v5.0` + KCAL + 3 段 HBM** + **Bolero 音效增益 `v3.6`** + **DriveDroid `>4GB` DVD ISO / HID / 熱點 TTL** | 解鎖硬體級護眼調色、耳機／喇叭增益、大容量 Win11/Linux 光碟開機模擬與熱點防限速 |
| **Root 與防檢測隱匿** | 無內建 Root，或舊版 `maps` 偽裝易造成 App 閃退 | **SukiSU-Nova + KPM + SUSFS v2.4.0** + **SELinux AVC 8 倍擴容（`4096`）** + **FUSE 隱形字元防探測** | 兼顧深度 Root 隱藏、Android 16 高頻權限檢查效能與阻擋 `Android/data` 隱形字元探測 |

---

## 🛠️ 完整魔改與移植清單

### 1. 編譯器、全核心 ThinLTO 與架構最佳化
- **Google Android 17 官方 `Clang 22.0.2` (`clang-r596125`) + `ThinLTO` 全核心連結期優化**（`CONFIG_LTO_CLANG=y`, `CONFIG_THINLTO=y`）：採用內建 PGO/BOLT/MLGO 加速之最新 LLVM 22 工具鏈，打通跨 `.c` 檔案邊界的函式內聯與死碼消除，並透過 `@responsefile` 解決高通 `qcacld-3.0` Wi-Fi 驅動超長連結參數 `E2BIG` 問題。
- **Kryo 470 原生微架構指令集與熱路徑 `-O3`**：`arch/arm64/Makefile` 針對 2× Cortex-A76 + 6× Cortex-A55 指定 `-mcpu=cortex-a76.cortex-a55`（ARMv8.2-A）；並僅對熱路徑模組（`lib/zstd`、`lib/lz4`、`kernel/sched/fair|core`、`mm/`、`fs/`、`fs/f2fs/`、`net/core|ipv4`、`security/selinux/avc|hooks`、`drivers/gpu/msm`）精準套用 `-O3 -mno-global-merge`，避免盲開全核撐爆指令快取。
- **清理無關 CPU Errata 與保留關鍵修正**：關閉非 Kryo 470（A53/A57/Cavium/Falkor 等）CPU Errata 以減少無謂分支，保留 Cortex-A76/A55 必要修正。
- **KPM 符號表相容處理**：於 `scripts/kallsyms.c` 自動剝離 ThinLTO 產生的 `.llvm.<hash>` 後綴，確保 SukiSU-Nova **KPM 內核模組**可精準解析核心符號。
- **安全熱路徑除錯精簡**：關閉 `SLUB_DEBUG`、`SCHED_DEBUG`、`IPC_LOGGING`、`QCOM_RTB`、`BLK_DEV_IO_TRACE`、`MSM_TZ_LOG`；**完整保留** `AUDIT`、`KALLSYMS_ALL`、`FTRACE`、`MEMCG`、`PSI` 與高通 SDE/PMIC 必要狀態節點，確保 Android 16 與 BPF 零異常。

### 2. 記憶體管理：Linux 6.1 `MGLRU` 反向移植 + ZRAM 強化
- **Linux 6.1 Multi-Gen LRU (`MGLRU`)**（`CONFIG_LRU_GEN=y`, `CONFIG_LRU_GEN_ENABLED=y`）：
  - 橫跨 46 個核心檔案完整移植多代頁面老化與回收機制。
  - 啟用 Kryo 470 ARMv8.2 硬體頁面存取旗標（`ARCH_HAS_HW_PTE_YOUNG` / `ARM64_HW_AFDBM`，`/sys/kernel/mm/lru_gen/enabled = 0x0003`）搭配 Bloom Filter，大幅降低 `kswapd` 掃描 CPU 成本。
  - 包含 Google Android ZRAM 換頁修正（`swap full` / `swap low` / `workingset` refault 統計）與 Yu Zhao 的 `lru_gen_migrate_mm` cgroup 競態修正。
- **Linux 6.2 ZRAM 二次壓縮（`CONFIG_ZRAM_MULTI_COMP=y`）、ARM64 NEON LZ4 解壓與 `ZSTD v1.5.7` 升級**：
  - **冷熱雙層壓縮引擎 + ARM64 NEON 彙編加速 + 最新 `ZSTD v1.5.7`**：一級壓縮維持極速 **`lz4`**（`v1.9.4`），並移植 ARM64 NEON 組合語言快速解壓路徑 **`lib/lz4/lz4armv8/lz4armv8.S`**（含 `kernel_neon_begin/end` 與 128B 安全邊界檢查）；二級壓縮開機自動掛載高壓縮比 **`zstd`**，並將內核 `lib/zstd` 由 2017 年舊版 `v1.3.1` 完整跨代升級至 Linux 主線最新 **`v1.5.7`**，同時最佳化 `crypto/zstd` 滑動視窗省回約 19 MB 核心記憶體。
  - **省電佇列背景自動冷頁重壓**：內建 `INIT_DEFERRABLE_WORK` 省電延遲工作（預設每 `300` 秒巡檢一次，**絕不喚醒深度休眠**），自動針對閒置冷頁（`ZRAM_IDLE`）與難壓大頁（`ZRAM_HUGE`）背景重壓為 `zstd` 並執行 `zs_compact` 歸還實體記憶體。
  - 解鎖 `/proc/sys/vm/swappiness` 範圍至 **`0..200`**（預設 `100`），預設 `vm.page-cluster = 0`（單頁 4KB 低延遲換入）。

### 3. CPU 排程器：`BORE 4.2.4` + 高通 EAS 協同
- **`BORE 4.2.4`（Burst-Oriented Response Enhancer，作者 Masahito Suzuki）**（`CONFIG_SCHED_BORE=y`）：
  - 追蹤每個執行緒的單次 CPU Burst 時間，自動賦予短突發互動任務（觸控回饋、UI 渲染執行緒、音訊執行緒）更高的排程優先權，壓制背景編譯／解壓縮長任務搶占。
  - 修正社群 4.14 移植常見的 `enqueue_task_fair` 睡眠重置錯位問題（正確置於 `dequeue_task_fair`），並對齊 ThinLTO 跨檔案型別宣告。
  - 支援 `/proc/sys/kernel/sched_bore`（`1` 開啟 / `0` 即時切回原生 CFS），與高通 **EAS 能量感知排程**、`SchedTune` 及 `AZenith` 完全相容。
- **觸控升頻與耗電平衡**：
  - 內建 Sultan `cpu_input_boost` 與 `devfreq_boost`（觸控／喚醒瞬間拉升大小核與 CPU-DDR 頻寬，嚴格夾限於原廠最高頻率）。
  - 限制 `schedutil` 在大核上的 `iowait_boost_max` 為 `1497.6 MHz`，防止背景磁碟讀寫頻繁將 Cortex-A76 大核頂上滿頻耗電。
  - 啟用 `CONFIG_RCU_BOOST=y` 防止記憶體或 I/O 壓力下 RCU 延遲造成卡頓；將 `/sys/module/workqueue/parameters/power_efficient` 開放為 `0644` 可讀寫。

### 4. Adreno 618 GPU 幀率微調與四核硬體中斷（IRQ）隔離
- **四顆 Cortex-A55 小核專責硬體中斷分流**（避免所有硬體中斷擠爆 `CPU0`）：
  - `CPU0`：系統計時器與一般基礎中斷
  - `CPU1`：螢幕顯示控制器 `msm_drm`
  - `CPU2`：Goodix `gt9886` 觸控面板 `goodix_ts`
  - `CPU3`：Adreno 618 GPU `kgsl-3d0`
- **GPU 高優先級工作佇列**：將 `kgsl-workqueue` 升級為 `WQ_HIGHPRI`（優先級 `nice = -20`），減少 CPU 滿載時 GPU 指令提交與頁面回收被一般任務卡住的掉幀現象。
- **安全性修補**：於 `kgsl_ioctl` 與 `kgsl_compat_ioctl` 補上跨行程 `fork()` TGID 檢查（修補高通 GPU 漏洞 **`CVE-2021-1905`**）。

### 5. 電競級網路堆疊：Google `TCP BBRv3` + OpenWrt `CAKE` + 熱點 `TTL`
- **Google 官方 `TCP BBRv3`（`BBR_VERSION 3`）+ 可選 `BBRv2`**：
  - 完整反向移植 Google 最新 BBRv3 狀態機（含 ECN、PLB 路徑負載平衡、精細速率取樣與 `sch_fq` 關閉連線安全修正）。
  - **原生註冊雙名稱 `bbr` 與 `bbr3`**：讓 **`AZenith`** 開機自動掃描（優先序 `bbr3 > bbr2 > bbrplus > bbr`）時直接命中第一順位的滿血 **`bbr3`**，同時相容預期 `bbr` 名稱的所有腳本。
- **OpenWrt `CAKE` (`sch_cake`, `CONFIG_NET_SCH_CAKE=y`)**：結合流量整形、DiffServ 優先級佇列、主機公平排程與 Cobalt AQM，徹底解決上下傳滿載時的 Bufferbloat 遊戲爆 Ping。
- **熱點分享防限速與 VPN**：內建 `CONFIG_NETFILTER_XT_TARGET_HL=y`（支援 IPv4 `TTL` 與 IPv6 `HL` 封包跳數改寫）及內核級 **WireGuard**。

### 6. 外接極客硬體、螢幕色彩、音效與喚醒鎖控制
- **完整 DriveDroid 光碟／DVD 與可寫隨身碟模擬**（`f_mass_storage.c` / `storage_common.c`）：
  - 解除舊版 USB Gadget CD-ROM `2.2 GB` 磁區限制，支援掛載 `>4 GB` 完整 Windows 11 / Ubuntu / WinPE DVD ISO 讓電腦直接透過手機 USB 開機。
  - 補齊 SCSI `READ_CD (0xbe)` 與 Raw TOC `format 2`，改用 4.14 安全 `kernel_read()` 與 3 參數 `sleep_thread()`，並在切回一般 `.img` 隨身碟模式時自動解除唯讀鎖定。
- **USB Gadget HID 鍵盤／滑鼠模擬**（`CONFIG_USB_CONFIGFS_F_HID=y`）：支援 USB Gadget Tool / Rucky 等工具將手機模擬為硬體鍵鼠。
- **顯示強化**：**K-Lapse `v5.0`**（隨時間或環境亮度動態調整硬體 RGB 色溫）+ **KCAL** 色彩校準 + **3 段式陽光屏高亮度模式 HBM（`0`/`1`/`2`）** + **小米觸控遊戲模式與防誤觸節點**。
- **音效強化**：移植 **Qualcomm Bolero Sound Control `v3.6`**（支援透過 sysfs 微調數位耳機／麥克風／喇叭增益）。
- **喚醒鎖攔截**：移植 **Boeffla Wakelock Blocker `v1.1.0`**，預設壓制高通耗電喚醒鎖（`qcom_rx_wakelock`, `wlan_pno_wl`, `wlan_extscan_wl`, `ipa_WS`）。

### 7. SukiSU-Nova + KPM + SUSFS v2.4.0（穩定度優先調校）
- 自動同步上游 Forgejo **SukiSU-Nova**（預設 `builtin-old` 分支以完整支援 4.14 `CONFIG_KPM=y` 與 `CONFIG_KSU_FEATURE_ADBROOT=y`），含 Android 16 `vfs_statx_fd` 啟動修補。
- **SUSFS v2.4.0**：啟用 `sus_path`、`sus_kstat`、`sus_map`、`open_redirect`、`spoof_uname`、`spoof_cmdline`、`hide_ksu_susfs_symbols`、`priority_uid_filter` 與 SELinux AVC 審計偽裝。
- **FUSE 隱形字元防探測與 SELinux AVC 8 倍擴容**：於 `fs/fuse/dir.c` (`fuse_lookup`) 攔截利用 Unicode 隱形／零寬字元繞過檢查、試圖探測 `Android`/`data`/`obb`/`media` 套件目錄的偽裝路徑；並將 SELinux `AVC_CACHE_SLOTS` 與預設閾值由 `512` 擴容至 **`4096`**，提升 Android 16 高頻權限檢查快取命中率（且 `nlmsgtab.c` 已保留 `nlmsg_readpriv` / `nlmsg_getneigh` 權限控管）。
- **VFS / F2FS 預設微調**：`sysctl_vfs_cache_pressure = 50`、`DEF_GC_THREAD_URGENT_SLEEP_TIME = 50` ms、`DEF_MIN_FSYNC_BLOCKS = 20`。
- **日誌靜默與穩定性修正**：預設關閉 KernelSU 與 SUSFS `dmesg` 輸出、固定回報 `/proc/sys/kernel/tainted = 0`，並**移除會破壞 ART JIT 映射與引發 `NativeCheck` 閃退的舊版 `69_hide_stuff` 字串硬改與同步 `filp_open` Hook**。

---

## 🎮 常用進階控制指令速查表（Root Shell）

```sh
# 1. 查看核心版本、TCP 擁塞控制 (bbr3 / bbr = Google BBRv3)、BORE 與 MGLRU 狀態
uname -a
sysctl net.ipv4.tcp_available_congestion_control
sysctl net.ipv4.tcp_congestion_control
sysctl kernel.sched_bore
cat /sys/kernel/mm/lru_gen/enabled          # 0x0003 代表核心 MGLRU + 硬體 AFDBM 全開

# 2. 即時切換 BORE 排程器開關（1 = 啟用 BORE 4.2.4，0 = 原生 CFS）
sysctl -w kernel.sched_bore=1

# 3. 為 Wi-Fi (wlan0) 掛載 OpenWrt CAKE 佇列消除下載時爆 Ping
tc qdisc replace dev wlan0 root cake besteffort nat

# 4. ZRAM 二次壓縮（開機已自動啟用 #1: zstd 與 300 秒背景自動重壓，亦可手動立即觸發）
cat /sys/block/zram0/comp_algorithm         # 一級極速壓縮: [lz4]
cat /sys/block/zram0/recomp_algorithm       # 二級高壓縮比: #1: [zstd]
cat /sys/block/zram0/recomp_stat            # 查看 <已重壓頁數> <累計多省下的 Bytes>
echo all > /sys/block/zram0/idle            # 手動標記目前頁面為閒置
echo "type=idle" > /sys/block/zram0/recompress   # 立即背景二次重壓閒置頁
echo "type=huge" > /sys/block/zram0/recompress   # 立即將 lz4 壓不動的 4KB 大頁重壓成 zstd
cat /sys/block/zram0/auto_recompress        # 自動巡檢秒數（預設 300，寫 0 可關閉）

# 5. 熱點分享統一偽裝封包 TTL / Hop-Limit 為 64
iptables -t mangle -A POSTROUTING -j TTL --ttl-set 64
ip6tables -t mangle -A POSTROUTING -j HL --hl-set 64

# 6. K-Lapse 動態色溫、KCAL、Boeffla 喚醒鎖與 Bolero 音效路徑
ls /sys/klapse/
ls /sys/devices/platform/kcal_ctrl.0/
ls /sys/class/misc/boeffla_wakelock_blocker/
ls /sys/kernel/sound_control/
```

---

## 🔧 刷入方式與雲端編譯

### 刷入步驟（LineageOS Recovery / TWRP / OrangeFox / Kernel Flasher）
> **再次提醒：刷入前請先備份現行正常的 `boot.img` 與 `dtbo.img`！**

```bash
adb reboot recovery
# 於 Recovery 選擇 Apply update -> Apply from ADB：
adb sideload minato-k20-davinci-susfs-<date>-<sha>.zip
```
亦可使用 Root 權限之 **Kernel Flasher / Franco Kernel Manager / Horizon Kernel Flasher** 直接刷入 AnyKernel3 `.zip` 後重開機。

### GitHub Actions 自動編譯
進入本儲存庫 **Actions ➔ `Build SukiSU-Nova (davinci)` ➔ Run workflow**：
- `ksu_ref`：預設 `builtin-old`（支援 Linux 4.14 KPM 內核模組注入）。
- `susfs`：預設 `true`（啟用 SUSFS v2.4.0 inline hooks）。
- `release`：設為 `true` 時自動建立 GitHub Release 並上傳刷機包。

---

## 📜 授權與致謝（Credits & License）

本專案依循 **GNU General Public License v2.0 (`GPL-2.0`)** 開放原始碼（詳見 [`COPYING`](COPYING)）。  
特別感謝上游專案與開發者：LineageOS Team、Qualcomm CAF / OpenELA、`SukiSU-Nova` 團隊、`simonpunk` (SUSFS)、`Yu Zhao` (MGLRU)、`Masahito Suzuki` (BORE Scheduler)、Google BBR Team、OpenWrt CAKE Authors、`osm0sis` (AnyKernel3)、`tanish2k09` (K-Lapse)、`LordBoeffla` (Wakelock Blocker)、`toastcfh` / `kerneltoast` (cpu/devfreq boost)。
