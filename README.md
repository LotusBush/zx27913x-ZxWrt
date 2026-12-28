# zx27913x-ZxWrt

面向 ZTE **ZX279131 / ZX279133 / ZX279132** 光猫与路由器的第三方 OpenWrt 固件仓库。

> **上游项目声明**
> 本项目基于 **ZWRT**（[fxfall/ZWRT](https://github.com/fxfall/ZWRT)，ImmortalWrt 25.12.1 + Linux 7.3.7 内核，面向中兴 ZX27913x 系列的全新重构分支）。
> 本仓库是在 ZWRT 基础上维护的第三方分支，**不是** OpenWrt/ImmortalWrt 官方仓库，也不以官方名义发布。
> 本分支的主要增量：新增并实机验证创维/中兴 **SKD848 (ZX279131)** 设备，补齐 GN28L95 光校准、出厂参数同步、PON/光信号 LED、硬件状态插件及常用 LuCI 应用。

## 设备支持情况

### ZX279131 目标（`target/linux/zx279131`）

| 设备 | Profile | 状态 | 说明 |
| :--- | :--- | :--- | :--- |
| ZTE/Skyworth **SKD848** | `zte_skd848` | **开发中 / 实机验证** | 本项目主开发设备。512 MiB DDR3、256 MiB SPI-NAND、4×GbE、MT7915 Wi-Fi 6、USB 3.0+2.0、GN28L95 BOSA。详见 [docs/SKD848.md](docs/SKD848.md) |
| Ruijie **T60G** | `ruijie_t60g` | 上游模板，未实机验证 | 同 SoC 的 GN28L95 参考机型，PON 流程基线来源 |
| ZTE **F4610U** | `zte_f4610u` | 上游模板，未实机验证 | |
| ZTE **F7610M0** | `zte_f7610m0` | 上游模板，未实机验证 | |
| ZTE **F7610U** | `zte_f7610u` | 上游模板，未实机验证 | |

### ZX279133 / ZX279132 目标（`target/linux/zte`）

沿用上游 ZWRT 支持的设备模板（STAR SG350H、ZTE SR1010/MAX、CMDC HX5-9saLite、ZTE F7005MV3、G7615/G7615AV5/G7615V2、F7615UV3b、F7015UV3b、G7715V5、Skyworth SK-D840N/SK-D849N CU 等）。各机型验证状态、分区方案和 TTL 刷机方法见上游文档索引 [docs/README.md](docs/README.md)。

## SKD848 当前功能状态

- **PON / 光模块**：ZX279131 独立 PON 驱动 + GN28L95 原生校准（`/usr/sbin/zte-pon-calibrate`），从 `wlan` (mtd7) JFFS2 的原厂 ASCII 校准表恢复；开机自动校准，`calib_status=applied`、571 字节。
- **出厂参数同步**：`zx279131-pon-mgr sync-factory` 解析 `parameter tags` (mtd5) 的 TAGH0201 paramtag，启动时自动把空/占位字段补全为出厂 SN、vendor、型号、硬件版本；不覆盖手工已填值。
- **PON 指示灯**：`zx279131-pon-leds` 服务按光模块 DDM 实测 rx_raw 与 ONU 状态驱动 `green:pon` / `red:los` / `green:net`（无光 LOS 闪；有光未注册 PON 闪；O5 PON 常亮）。
- **Wi-Fi**：MT7915 DBDC（`mt7915e`），从 `wlan` 分区提取原厂 EEPROM 校准；`eeprom load fail, use default bin` 为无 efuse 板子的正常回退日志。
- **硬件状态页**：`luci-app-zx279131-hw`（适配 131 驱动 sysfs/debugfs，显示 CPU/内存/光参数/端口/PP offload）。
- **默认主题**：Carbon；内置中文。
- **扩展应用**：`luci-app-iptv`、`luci-app-passwall`（含 Xray / sing-box 等组件；暂不含 shadowsocks-rust，见下）。

### 已知问题 / 未完成项

- **有线口偶发需要拔插网线一次才通**：根因未定位（`450-net-zx279131-eth.patch` 的 PHY 轮询状态机仍在排查）。
- **PON 模式**：ZX279131 当前驱动走 XG-PON 通路（原厂为 GPON/多模设备），接入非 XG-PON OLT 时可能停在 O1。
- **Passwall**：`shadowsocks-rust` 变体未打包。当前 ZWRT 的 rust 1.96.0 宿主构建需从 rust CI 下载已失效的 llvm 包（HTTP 404），已禁用 `Shadowsocks_Rust_*` 选项，其余核心正常。
- `zx279133-watchdog` probe 报 `reset mask did not latch`（未评估影响）。

## 编译方法

推荐 Ubuntu 22.04/24.04（x86_64），至少 16 GiB 内存，建议把编译目录放在大盘分区。

```bash
# 1. 安装依赖
sudo apt update
sudo apt install -y build-essential clang flex bison g++ gawk git gettext \
  libncurses-dev libssl-dev python3 python3-setuptools rsync swig unzip \
  zlib1g-dev file wget libelf-dev libdw-dev

# 2. 克隆与更新 feeds
git clone <本仓库地址> zx27913x-ZxWrt
cd zx27913x-ZxWrt
cp feeds.conf.default feeds.conf      # 若仓库已带 feeds.conf 可跳过
./scripts/feeds update -a
./scripts/feeds install -a

# 3. 选择 SKD848 目标
make menuconfig
# Target System  -> ZTE ZX279131
# Subtarget      -> Generic
# Target Profile -> ZTE SKD848
# （可选）Target Images -> 勾选 ramdisk 以同时生成 initramfs

# 或使用命令行快速生成 .config
cat > .config <<'CFG'
CONFIG_TARGET_zx279131=y
CONFIG_TARGET_zx279131_generic=y
CONFIG_TARGET_zx279131_generic_DEVICE_zte_skd848=y
CFG
make defconfig

# 4. 下载源码包并编译
make download -j$(nproc)
make -j$(nproc)
```

产物路径：`bin/targets/zx279131/generic/immortalwrt-zx279131-generic-zte_skd848-squashfs-sysupgrade.bin`。

编译 ZX279133/132 设备时把第 3 步换成 `Target System -> ZTE SoCs` → `ZX279133 based boards` → 对应 Profile（与上游一致），产物位于 `bin/targets/zte/zx279133/`。

### 编译注意事项

- 修改 `files/` 下脚本或包内文件后，相关包必须带 `PKG_FILE_DEPENDS`（或删除 `build_dir/...` 下旧目录），否则镜像里仍是旧内容。
- 修改 `.config` 后如果 `make` 正在运行，必须终止后重新启动 `make`，运行中的 make 不会读取新配置。
- SKD848 出厂参数、校准分区（`u-boot`/`loader`/`others`/`parameter tags`/`wlan`/`awifi`）只读保留，不要擦写。

## 刷机与恢复

SKD848 使用 **kernel 槽模式**（`kernel1` @ 0x2200000，32 MiB，ZTE 131 供应商头 0x1e0 + 64-bit FIT）。日常升级在 LuCI 或 SSH 中执行标准 `sysupgrade` 即可，无需改 U-Boot 环境。首次从原厂切换需按 [docs/SKD848.md](docs/SKD848.md) 的说明操作，严禁擦除原厂保留分区。

## 文档

- [docs/SKD848.md](docs/SKD848.md)：SKD848 设备分析（硬件、分区、DTS、PON/光校准、LED、出厂参数、Wi-Fi、插件适配）。
- [docs/SKD848-development-log.md](docs/SKD848-development-log.md)：开发记录与踩坑总结（尤其是 PON 校准全过程）。
- [docs/README.md](docs/README.md)：上游各机型 TTL 刷机与分区红线索引。

## 致谢与许可

- 上游：[ZWRT](https://github.com/fxfall/ZWRT)（[fxfall](https://github.com/fxfall)）及 OpenWrt / ImmortalWrt 社区。
- 参考：PonWrt / immortalwrt-wen、pbs05/openwrt-pon-drivers、T60G 贡献代码等。
- 本项目遵循 GPL-2.0-only 及各软件包原有开源许可证。
