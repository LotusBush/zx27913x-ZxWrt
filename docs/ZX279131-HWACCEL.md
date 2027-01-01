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

## 3. 端口回退实验已被实机否定（f065186f3c）

`444-port-priv-fallback` 候选在 SKD849 上验证：运行内核确有 `zx279131_eth_port_index`，基础链路仍通，但 `rej[42]` 继续随流增长、`flows_active=0`。因此该方案没有形成进展，已从主线撤下；不再继续加指针打印或刷同类诊断版。

这次失败说明需要换掉的是**入口归属模型**，不是再寻找一种 `lanN` 映射技巧。

## 4. 当前修复：BIND 时固定入口，每口 callback 认领流（待实机）

内核 `nf_flow_offload_tuple()` 遍历 flowtable 的 `flow_block.cb_list`，逐个调用 `block_cb->cb()`。旧 ZWRT 也按 `dev` 保存每口 block 上下文。当前 PonWrt 移植代码却把四个 LAN 口合并为一个 `ident=eth` 的 callback，然后在下发时重新 `dev_get_by_index()` 并反查端口；这条反查链在 ZWRT 7.3 实机上全部失败，而 BIND 阶段同一 `zx_pp_map_in_port()` 已成功。

`444-zx279131-pp-offload-bind-ingress.patch` 改为：

1. LAN 在 `zx279131_pp_setup_tc(FLOW_BLOCK_BIND)` 收到真实 `ndev` 时完成一次映射，把 `ndev->ifindex` 和 `bind_port` 保存到 `zx_pp_block_ctx`。
2. callback 的 identity 从共享 `eth` 改为每口 `ndev`，BIND/UNBIND 对称；下发时 `tuple->iifidx` 必须等于该上下文的 `ifindex`，非本口流立即交回内核遍历下一回调。
3. Wi-Fi indirect BIND 已分配 IDM slot，直接把 `0x10 + slot` 保存为 `in_port`。
4. `zx_pp_flow_replace()` 只使用 BIND 保存的入口，不再调用 `dev_get_by_index()` 后重新映射硬件入口。`indev` 仅保留用于后续 MAC/桥接等语义。
5. 不修改任何 MMIO、CLA/BRG 表项或 PON/UNI 描述符编码。

这是调用模型修正，不是寄存器实验。实机判据：

- 非 owner callback 的 `rej[12]` 增长是正常的；owner 应继续走到后续阶段。
- 原 `rej[42]` 反查路径已经删除，不能再以它判断结果。
- PON↔LAN/Wi-Fi：应看到 `flows_active/added` 和真实硬件字节，先恢复 PonWrt 原有 L3 范围。
- UNI↔UNI：若继续到 `rej[41]`，证明已经越过往日建流入口，下一步才是该分支所需的单 bank/原厂 L3 数据面开发。
- `flows_active>0` 仍不等于转发成功，必须同时验证吞吐、CPU、双向流量和 LuCI/L2 基线。

上一候选 `2027-01-01-22-38-09` 已被上述实机结果否定，不作为可用版本推荐。

## 5. 有线 UNI L3：字段等价推导与本次隔离范围

用户已明确：当前不能为测试 PON L3 而接入光纤并中断现有宽带，验收先只看 UNI L3。单独 BIND 修复不会使 UNI 流越过原 `rej[41]`，因此不作为单独候选交付。

`445-zx279131-pp-offload-wired-uni-l3.patch` 只新增 **非桥接、物理 LAN→物理 LAN** 的 L3 流。旧 ZWRT 单 bank 代码的字段为：

```text
d[0] = in_port<<9 | out_port<<4 | BIT(30) | 0x84
d[1] = (out_port&1)<<31 | 0x38008000
d[2] = base | (out_port>>1)
bank = 0
```

当前驱动公共写法的等价条件为 `dir=UP(bank0)`、`tcont_field=in_port`、`queue_field=out_port`、`gem_field=0`。这不是另猜一组寄存器值，而是对两套 C 代码位域逐项做代数对应。L3 NAT/MTU 等其余 action 位仍由当前驱动生成，不删除。

selector 使用当前表已有的每入口布局：IPv4 `(in_port+1)*4+2`，IPv6 `(in_port+1)*4+3`。PON 流仍使用原全局 L3 selector，不变。

### 与历史相似实验的严格区别

- 12 月 29 日旧实验把 UNI、Wi-Fi/IDM 同时放行，Wi-Fi 断链使整体测试失效；本版只允许 `!is_bridge && in_port<4 && out_port<4`，Wi-Fi/IDM 不进新分支。
- 早期版本缺每入口 selector；本版使用现有表中按入口的 rule。
- 后续多版夹带 `CFG0/CFG1/BRG/ISOLATE` 改动并引发环回；本版完全不改这些寄存器及其初始化。
- 本版只回答一个问题：**有线 UNI 路由 L3 能否建流并实际转发**。Wi-Fi L2/L3 和桥接硬件化仍留待这条链路认证后分别开发。

验收必须包含：`flows_active/added`、`active_flows` 条目与硬件字节、UNI 路由实测吞吐和 CPU、回程流量、基础 LuCI/L2。若只建流但无硬件字节或业务不通，仍判失败。

构建候选：`2027-01-01-23-22-35`，两版均通过内核/完整镜像门禁，尚未实机认证。

- SKD849 `zwrt-zx279131-skd849-unil3.bin`：SHA256 `338e37045803fe6d7d83f83cf4d9a5d035611280565632b156808d57e5636e89`
- SKD848 `zwrt-zx279131-skd848-unil3.bin`：SHA256 `fa515d34d0bc397e1fcbb73af7dde24be0142d1fd7bbd8b7107f42b4911663f5`

## 6. 不再重复的旧路

- 不再用单个 `CFG0/CFG1/OTH_IDX/BRG/ISOLATE` 值替换来“试出”L2/L3；2026-12-29 至 30 日已有多次断网或无卸载效果的实机否定记录。
- 不把 SKD848/SKD849/F7610M 的不同构建常量互相照抄；跨设备只共用经指令级证明的寄存器语义和动态参数推导。
- 不把 PonWrt 的 PON↔UNI 双 bank 编码直接用于 UNI↔UNI；源码当前明确在该方向返回 `-EOPNOTSUPP`。
- 不把 ZWRT 旧单 bank 代码视为已认证的完整 L3 方案；移植前仍需逐项核对 tuple 方向、selector、hash 和出口语义。
- 不根据编译日期猜运行版本；必须查新代码标记、符号和实机行为。2027-01-01 设备编译日期未变，但日志已经证明 `8ab73f6be1` 在运行。

## 7. 权威参考资料

- 本仓库 git 历史及 `docs/SKD848-development-log.md`。
- PonWrt `docs/SKD849-OEM-HWACCEL-REBUILD.md`：原厂 BRG/CLA/IDM 反编译记录，含历史更正。
- PonWrt `docs/SKD849-PP-COMPAT-AUDIT.md`：上游与 OEM 路径的兼容性审计。
- PonWrt `docs/SKD849-ZWRT-SINGLEBANK-AUDIT.md`：双 bank 与旧 ZWRT 单 bank 的源码级差异。
- 原厂模块：开发机 `/home/work/tmp/skd849-rootfs/kmodule/`、`/home/work/zx21973x/temp/a_backup/skd848/kmodule/`、`/home/work/tmp/f7610m-re/`。
