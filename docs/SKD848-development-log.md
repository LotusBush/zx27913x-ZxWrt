# SKD848 (ZX279131) 开发记录与踩坑总结

记录本仓库在 ZWRT（上游）基础上添加 SKD848 的全过程、验证证据和踩过的坑，重点保留 PON 光校准的曲折经过。
日期均为北京时间。

> ZX279131 当前 L2/L3/Wi-Fi 硬件卸载主线、实机拒绝点和候选验证见 [ZX279131-HWACCEL.md](ZX279131-HWACCEL.md)。

## 1. 项目基线与分支

- 上游：`fxfall/ZWRT`（ImmortalWrt 25.12.1，Linux 7.3.7），面向 ZX279133/ZX279132/ZX279131。
- 本分支在 ZWRT `next`（本地跟踪分支 `zwrt-upstream/next`）基础上开发；SKD848 为 ZX279131 目标下新增机型，板级文件集中在：
  - `target/linux/zx279131/files/arch/arm64/boot/dts/zte/zx279131-zte-skd848.dts`
  - `target/linux/zx279131/image/boards/zte_skd848.mk`、`image/skd848/*`
  - `target/linux/zx279131/base-files/...`（板级脚本/服务）
  - `package/zx279131/zx279131-pon-tools/`、`package/zte/zte-pon-calibrate-131/`
  - `package/custom/luci-app-zx279131-hw/`、`luci-app-iptv/`、`luci-theme-carbon/`

## 2. 阶段一：机型接入与内核槽启动

- SKD848 原厂布局与 T60G 不同：U-Boot 从 `kernel1`（0x2200000，32 MiB）读取带头部（0x1e0 字节，头 CRC @0x118）的 64-bit FIT；rootfs/overlay 在 `ubiconcat0/1a/1b` 拼接出的 202 MiB UBI 中。
- 实现 `skd848-kernel-slot`（`image/skd848/mk-slot.py` + 模板头 `skd848_slot_hdr.bin`），`IMAGES = sysupgrade.bin`（sysupgrade-tar + metadata）。
- DTS 采用最小 Board DTS：只描述内存、SPI-NAND 分区、4×GbE PHY、i2c0 BOSA、LED、按键；曾试过 env 模式，实机确认行不通，统一为 kernel 槽模式。
- 过程中验证/回退过的错误尝试（均保留提交记录）：
  - 参照 SK-D847N 把 BOSA 改到 i2c-gpio（gpio0.7/0.8）+ `pad-cfg`：实机不通，已全部 `Revert`，恢复硬件 i2c0。
  - `pon_i2c` 节点放错层级、把 `GN28L95_datas` 喂到 `/etc/pon-calib` 等猜测性改动：无证据且不对，已回退。
- 教训：**兄弟机型的 GPIO/I2C 不能直接照抄**，以实机 `/sys/bus/i2c/devices`、i2cdetect、驱动 probe 日志为准。

## 3. 阶段二：Wi-Fi 恢复（也是最开始接入时的阻塞）

- 现象：mt7915e 加载失败/panic。
- 修复链（commit `94de02b9bc` 等）：
  - `242-pci-zx279131-pcie.patch` 补齐 PCIe CCI 使能与 sysctrl 寄存器配置（对照 PonWrt 同 SoC 驱动）。
  - mt76 增加 `0155-mt7915-tasklet-kill-on-stop-hardware.patch`，probe 失败路径不再在 tasklet 里 panic。
  - `skd848-caldata`（`START=05`）在 kmodloader 前从 `mtd:wlan` 提取 `MT7915_EEPROM.bin` 到 `/lib/firmware/mediatek/mt7915_eeprom*.bin`；`11-mt7916-caldata` 作为 hotplug 兜底。
- 结论：启动日志 `mt7915e ... eeprom load fail, use default bin` 不是故障，而是无 efuse 板子的正常回退（该 warning 由 `mt7915_eeprom_init()` 在 `-EINVAL` 时打印，之后加载的 `mt7915_eeprom.bin` 就是 wlan 校准）。
- 另：`skd848-caldata` 若见 `/lib/firmware/mediatek/mt7915_eeprom*.bin` 已存在会直接 `return 0`——因此固件里不能预置同名默认文件，否则会跳过 wlan 提取。

## 4. 阶段三：PON 光校准（耗时最久，单独展开）

### 4.1 走错的路线

1. 起初在 PonWrt（6.18）上做光校准，用错误分区/猜测流程，读数完全不对；后按要求全部撤掉。
2. 回到 ZWRT 后，先手写精简版 `program_gn28l95_ascii()`，从 `wlan` 取 ASCII 表直接按顺序写，读数依旧错误：
   - 一开始表序/页搞错（Bias/Mod 顺序颠倒）；
   - 更关键的是 `A2_Table_2` 按文件行序写入，导致 128 个寄存器中 120 个错位；
   - 同时受 build_dir 缓存影响，改完源码但镜像里还是旧二进制（“calib_status=applied” 假象）。

### 4.2 用原厂证据定案

用原厂 `/bin/bobtest` 反汇编（`write_all_datas_to_GN28L95`，0x11394–0x1150c）拿到确凿证据：

- 写入顺序/页：`A2_Lower`(page 0x00) → `Modulation_LUT`(0x04) → `Bias_LUT`(0x05) → `APD_LUT`(0x06, 0xc0 起) → `A2_Table_2`(0x02, 0x80 起) → `0x7f=0x02`。
- 总长 571 字节。
- `A2_Table_2` 用 128 项 **名字→偏移** 表（`.rodata @0x261a4`，65 字节/项，首字节即偏移）：`SAFE_MODE_STARTUP→0x88`、`EEPROM_CTRL→0xc2` 等；0..7 行与文件同序，8..64 偏移 +1，65..125 偏移 +2。
- 原厂真正使用的 ASCII 数据在 `wlan` 分区（`GN28L95_datas` / `GN28L95_datas_backup`）；`S99modules` 会把 `/userconfig`、`/wlan`、`/etc` 三处做 md5 互补。
- 反汇编还确认原厂不会写 0x7b–0x7e 解锁序列；我们驱动里既有的 `bosa_unlock_ff` 保留未动。

对应提交：

- `795cdb9aea`：`pon_calibrate.c` 增加 `gn28l95_tbl2_map[128]` + `load_gn28l95_tbl2_named()`，修正表序/页。
- `da3fbfcb99`：`zte-pon-calibrate-131` 补 `PKG_FILE_DEPENDS`（`$(TOPDIR)/package/zte/zte-core/src` 等），解决 build_dir 旧源码缓存——之前二进制 65499 B，重建后 69595 B，含新符号。
- `3a141f1809`：用 ZWRT 原生完整 `zte-core/src/pon_calibrate.c` 编译独立校准器，替代手写精简版。

### 4.3 结果

设备启动日志显示 `calib_status=applied`、`calib_bytes=571`、`calib_part=mtd7`；插件读数恢复正常（用户确认“这次读数正常了”）。
排障中总结的硬规则：

- 改包内 `files/` 或源码后，**必须**有 `PKG_FILE_DEPENDS` 或删除 `build_dir` 下旧目录；发布前用 `strings`/大小/md5 验证新二进制真的进了镜像。
- 结论必须来自反汇编/实测；rootfs 里存在某文件不等于原厂在用（曾因拿 `/etc/pon-calib/*` 充数被批）。

## 5. 阶段四：出厂参数同步（SN/MAC/型号）

- `parameter tags`（mtd5，JFFS2）中的 `paramtag`（TAGH0201）存储出厂参数。
- `zx279131-pon-mgr` 新增 `factory_load()` / `sync_factory_cmd()`：
  - `status-json` 的 `factory` 段输出真实 model/SN/vendor_id/vssn/MAC；
  - `sync-factory` 只补空/占位值（`ZTEG00000000`、`000000000000`），不覆盖手填值；
  - `init.d/zx279131-pon` 在 `config_load pon` 前自动执行一次。
- 修复 `find_mtd_num` 的 `substr` 预算错误（`RLENGTH-4` → `RLENGTH-3`），否则找不到 mtd5。
- 实测（开机后 uci）：`serial_number=SKYWA8046CF0`、`vendor_id=SKYW`、`equipment_id=SK-D848`；`factory` JSON 中 MAC `34:aa:31:fe:e9:90`、VSSN `CIOT1059A110`。
- 用户关心点：自动同步只在字段为空或占位时触发，不会覆盖插件里手工设置的参数。

## 6. 阶段五：LED 服务（三次修正）

1. 新增 `zx279131-pon-leds`（纯 shell 守护）+ `init.d/zx279131-pon-leds`（procd，`START=50`）。
   - LED 匹配用 `/sys/class/leds/*/uevent` 的 `OF_FULLNAME=.../led-pon|led-los|led-net`，避免硬编码 gpio 号。
   - 规则来自 ZWRT `zte-pond` 状态机（O5 常亮等）。
2. 第一次写入镜像时，脚本是在构建开始之后才加入的，用户刷的镜像里没有（`green:pon/red:los` trigger 仍为 none）→ 重新构建打包。
3. 规则被实测推翻两次：
   - 用 `xgtc_sync != 1` 判定无光 → 有光未注册也闪 LOS 红灯（用户反馈“有光信号怎么还闪”）。
   - 改用 `phy_ready` → 无光纤时 CDR 锁噪声使 `phy_ready=1`，导致无光时 PON 灯在闪（用户反馈“没接光纤怎么注册灯在闪”）。
   - 最终改用 BOSA DDM `rx_raw > 0` 作为有光判定（`rx_raw=0` 无光、`rx_power_dbm` 为空；有光时有值）。实机无光纤验证：`red:los` timer 250/250、`green:pon` 灭。
- 结论：**ZX279131 的 `rx_los` 字段不可靠、`phy_ready` 也不代表有光，只有 DDM `rx_raw` 可信**。

## 7. 阶段六：LuCI 应用与硬件状态插件

- **Carbon 默认主题**：包已在板级默认列表，但设备 `luci.main.mediaurlbase` 仍是 `/luci-static/design`。原因：`30_luci-theme-carbon` 与 `30_luci-theme-design` 都只在首次（`PKG_UPGRADE!=1`）设置默认，design 先/后覆盖。解决：新增 `31_luci-theme-carbon-default` 最后执行强制设 Carbon。
- **IPTV**：从 PonWrt `feeds/pon_userspace/luci-app-iptv` 拷贝到 `package/custom/luci-app-iptv`；依赖 `luci-base + firewall4 + kmod-nft-bridge`，已启用并生成 `S19iptv`。
- **Passwall**：来自 ZWRT luci feed，板级启用。
  - 踩坑：启用后被依赖 `shadowsocks-rust` 触发 `package/feeds/packages/rust` 宿主编译，rust 1.96.0 构建需下载 `ci-artifacts.rust-lang.org/.../rust-dev-1.96.0...tar.xz`，HTTP 404（旧 nightly 被清）。
  - 处理：暂时关闭 `Shadowsocks_Rust_Client/Server` 与 `shadowsocks-rust-*`，保留 Xray、sing-box、haproxy、v2ray-plugin 等。
- **luci-app-zx279131-hw**：来自 PonWrt `package/custom/luci-app-zx279131-hw`（并修正 `read_text` 的 `trim(data)`）。
  - 原版读 133 `zte-pond` 的 `/sys/kernel/debug/zx279131-xpon/status` 和 `/usr/sbin/ponctl`，131 上不存在 → 改读 `pon0/xpon/*`、`bosa_ddm`、`zx279131-pon-mgr status-json`。
  - PP offload 原版路径 `/sys/kernel/debug/zx279131-pp/offload` 不存在 → 回退读 `/sys/kernel/debug/zx279131_pp_offload/status`。

## 8. 构建/发布流程踩坑

- **`make` 运行中改 `.config` 无效**：running make 不会重读配置；必须杀掉 `make`（按 PID，不要 `pkill -f` 误杀自己）再重启。
- **文件型包缓存**：`zx279131-pon-tools`、`zte-pon-calibrate-131` 都补了 `PKG_FILE_DEPENDS`。
- **构建空间**：编译在 `ubuntu-make`（10.16.1.10）的 `/home/work`（大分区）中进行，禁止在 `/tmp` 等根分区放源码/构建树。
- **发布规范**：产物复制到 `/home/work/firmware/zx27913x/skd848/sysupgrade/<北京时间>/`（文件名 `zwrt-skd848-sysupgrade.bin` + `.sha256`，HTTP 服务 `http://10.16.1.10:8090/...`），并同步到调试机 `D:\tftp32\zwrt-skd848-sysupgrade.bin`，用 SHA256 核对。
- 历史发布中曾出现一次 09:55 镜像因为校准器是 build_dir 缓存导致 WiFi `xz decompression failed`（镜像本身完好，重刷恢复）；根因就是上述缓存问题。

## 9. 当前未解决/待办

1. **有线口偶发需拔插一次才通**：根因未找到。已阅读 `450-net-zx279131-eth.patch` 的 `zx_phy_poll_work`（100 ms 轮询 PHY reg 0x19/0x1a，`speed_code==3` 直接 continue、`phy_last_status` 初值 -1 等疑点），但尚未定位与修复。注意该补丁与上游 `zwrt-upstream/next` 逐字节一致。
2. **PON 模式**：ZX279131 当前驱动为 XG-PON 通路（T60G 基线），原厂为 GPON/多模；接入 GPON OLT 时可能停在 O1。`mode` uci 目前只影响 OMCI 辅助逻辑，不切换底层模式。
3. **Passwall 的 shadowsocks-rust**：缺 rust 1.96.0 对应 llvm 包，未编入。
4. `zx279133-watchdog probe error -EIO: reset mask did not latch`：不影响启动，未评估。
5. `paramtag` 2179（721452086）语义、LOID/密码回填：原厂字段语义未完全确认，sync-factory 暂未写 LOID。

## 10. 经验清单（给后来者）

- 先读驱动与插件接口再改；不要凭注释或“rootfs 里有”下结论。
- 校准/寄存器类改动必须有原厂反汇编或实机读数对照。
- 每次改动要验证产物（`strings`/大小/md5/设备上实际行为），不要只看 `applied` 状态。
- LED/光状态不要猜位定义；用实测反差（插/拔光纤的 sysfs 对比）确认。
- 任何跨机型“照抄”的 GPIO/总线/分区设置，默认当作错误，实机验证后再保留。
