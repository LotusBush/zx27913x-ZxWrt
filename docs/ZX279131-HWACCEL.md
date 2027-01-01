# ZX279131 硬件加速开发现场（SKD848 / SKD849）

最后更新：2027-01-01（北京时间）。本文只记录有源码、反编译或实机读数支撑的事实；历史候选和已被推翻的判断保留在提交历史与 PonWrt 反编译文档中，不作为当前结论。

## 1. 目标与项目边界

- 主项目：`zx27913x-ZxWrt`；`zx27913x-PonWrt` 是实验参考和驱动来源。
- 两机必须同时构建：SKD848（SPI-NAND / MT7915）、SKD849（并行 NAND / MT7916）。除板级差异外，ZX279131 网络修复共用。
- 目标不是只完成 PON 光猫模式，而是覆盖 LAN/Wi-Fi 的 L2 桥接和 L3 路由硬件卸载。当前尚未完成，不能用构建成功代替实机认证。
- 2026-12-31 已实机确认：移植 PonWrt 驱动后，有线 LAN L2 转发正常；当时有线 L3、Wi-Fi L2/L3 仍未吃上硬件加速。

## 2. 当前驱动链与已证实的闸门

2026-12-31 的驱动整组替换见 commit `2347da1cf4`。当前使用 PonWrt 的 `zx279131_eth.c/.h`、`zx279131_pp_offload.c` 和 PON 接口，不再混用旧 ZWRT T60G 驱动。

### IDM IRQ

- ZWRT `zx279131.dtsi` 原来只有 PP IRQ SPI 39，导致 `idm_ready=0`，`zx279131_pp_offload_setup_tc()` 在入口直接拒绝。
- commit `db86271d04` 补入 IDM IRQ SPI 38。
- SKD849 实机随后出现 `ZX279131 IDM initialized`，`idm_ready: 1`，`phy0-ap0`、`phy1-ap0` 均能分配 IDM 槽位。这证明 IRQ 修复生效，但不代表流已经成功下发。

### flowtable → PP 的实际拒绝点

只读诊断提交：

- `33aca41b0d`：统计 BIND、block callback、flow replace 和第一组拒绝原因。
- `63b4879a94`：给 `out_put_in` 的静默返回路径编号。
- `8ab73f6be1`：按实际 `indev` 类型选择 LAN/Wi-Fi 映射，并加 cookie 去重与 `ZXPP flow_replace` 日志。

SKD849 实机（当前运行代码含 `8ab73f6be1` 的打印标记）显示：

```text
bind_lan=24 bind_indr=18
flow_replace=11154(lan=3718,indr=7436)
rej[12]=7436  rej[42]=11154
flows_active: 0 added: 0 failed: 0
idm_ready: 1
```

`dmesg` 同时给出真实输入设备：

```text
ZXPP flow_replace: iif=4 ctx_if=0  indr=0 indev=lan3
ZXPP flow_replace: iif=5 ctx_if=15 indr=1 indev=lan4
ZXPP flow_replace: iif=5 ctx_if=16 indr=1 indev=lan4
```

结论只到这里：内核确实持续下发流；`rej[12]` 是两个 Wi-Fi indirect callback 对非本设备 ifindex 的重复过滤；LAN/non-indirect 流全部死在 `rej[42]` 的入口端口映射。`added=0 failed=0` 不能解释为“没有收到流”。

## 3. 2027-01-01 端口私有数据回退（待实机）

源码核对发现：`zx279131_pp_setup_tc()` 在 FLOW_BLOCK_BIND 阶段也调用 `zx_pp_map_in_port()`，而 `bind_lan` 已有成功计数；同一函数在 flow replace 阶段却对正常 `lan3/lan4` 全部失败。因此不能简单得出“LAN 口未注册”。

补丁 `444-zx279131-pp-offload-port-priv-fallback.patch` 做且只做软件端口解析改动：

1. 保留原有 `eth->ports[i]->ndev == dev` 映射。
2. 失败时调用 `zx279131_eth_port_index()`。
3. 该函数先核对 `dev->netdev_ops == &zx_port_netdev_ops`，确保只能读取本驱动 netdev 的私有数据；再核对 `zp->eth == eth`、`zp->ndev == dev` 和 `0 <= zp->port < ZX_NR_PORTS`，从 `zx_port` 取硬件端口号。
4. 不解析 `lanN` 名字，不修改 MMIO、CLA、BRG、IDM 描述符或 PON 编码。

未跟踪的早期 `lanN` 字符串回退草稿没有采用；原件保存在开发机 `/home/work/tmp/444-lann-fallback-original-20270101.patch`。

### 构建结果（候选，不是完成版）

发布目录：`2027-01-01-22-38-09`

- SKD849 `zwrt-zx279131-skd849-portmap.bin`
  SHA256 `ad03597f384ada31a0db31b27926e8689ac3d2eabe30577a76eeefb6356543f3`
- SKD848 `zwrt-zx279131-skd848-portmap.bin`
  SHA256 `93c4c9f226eb09f2d2b57c1543c381ecfa537791774fffdb51fee4d0df1ffae9`

两版均通过：补丁 dry-run、内核编译、实际编译树源码/对象检查、完整镜像构建。尚未实机验证，不能写成“卸载已修复”。

## 4. 下一版实机判据

先在 SKD849 验证，SKD848 同源复测：

1. 基础 L2、LuCI、DHCP、PON 管理状态保持正常；有异常立即停止，不继续叠加硬件表改动。
2. 跑一条有线 L3 流，读取 `/sys/kernel/debug/zx279131-pp/offload` 的 `dbg:`。
3. `rej[42]` 停止增长才说明本补丁越过了目标断点。
4. 若出现 `rej[43]`，是出口映射；若出现 `rej[41]`，则已到达源码中明确的 UNI↔UNI `-EOPNOTSUPP` 分支，需进入单 bank/原厂 L3 契约开发。
5. `flows_active>0` 仍不等于转发成功；必须同时看 `active_flows` 字节、`hw_bytes_total`、实际吞吐、CPU 和链路稳定性。

## 5. 不再重复的旧路

- 不再用单个 `CFG0/CFG1/OTH_IDX/BRG/ISOLATE` 值替换来“试出”L2/L3；2026-12-29 至 30 日已有多次断网或无卸载效果的实机否定记录。
- 不把 SKD848/SKD849/F7610M 的不同构建常量互相照抄；跨设备只共用经指令级证明的寄存器语义和动态参数推导。
- 不把 PonWrt 的 PON↔UNI 双 bank 编码直接用于 UNI↔UNI；源码当前明确在该方向返回 `-EOPNOTSUPP`。
- 不把 ZWRT 旧单 bank 代码视为已认证的完整 L3 方案；移植前仍需逐项核对 tuple 方向、selector、hash 和出口语义。
- 不根据编译日期猜运行版本；必须查新代码标记、符号和实机行为。2027-01-01 设备编译日期未变，但日志已经证明 `8ab73f6be1` 在运行。

## 6. 权威参考资料

- 本仓库 git 历史及 `docs/SKD848-development-log.md`。
- PonWrt `docs/SKD849-OEM-HWACCEL-REBUILD.md`：原厂 BRG/CLA/IDM 反编译记录，含历史更正。
- PonWrt `docs/SKD849-PP-COMPAT-AUDIT.md`：上游与 OEM 路径的兼容性审计。
- PonWrt `docs/SKD849-ZWRT-SINGLEBANK-AUDIT.md`：双 bank 与旧 ZWRT 单 bank 的源码级差异。
- 原厂模块：开发机 `/home/work/tmp/skd849-rootfs/kmodule/`、`/home/work/zx21973x/temp/a_backup/skd848/kmodule/`、`/home/work/tmp/f7610m-re/`。
