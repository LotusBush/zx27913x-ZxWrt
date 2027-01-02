# ZX279131 硬件加速开发现场（SKD848 / SKD849）

最后更新：2027-01-02（北京时间）。本文只记录有源码、反编译或实机读数支撑的事实；历史候选和已被推翻的判断保留在提交历史与 PonWrt 反编译文档中，不作为当前结论。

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

## 4. BIND 时固定入口，每口 callback 认领流（已实机确认）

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
- PON↔LAN/Wi-Fi：目前只确认可建 CLA 表项，尚无实机硬件字节证明已恢复卸载；不能用 PON 光纤作当前验收。
- UNI↔UNI：若继续到 `rej[41]`，证明已经越过往日建流入口，下一步才是该分支所需的单 bank/原厂 L3 数据面开发。
- `flows_active>0` 仍不等于转发成功，必须同时验证吞吐、CPU、双向流量和 LuCI/L2 基线。

上一候选 `2027-01-01-22-38-09` 已被上述实机结果否定，不作为可用版本推荐。

## 5. `unil3-r1` 实机否定结论：建流成功但零硬件转发

构建候选 `2027-01-01-23-22-35`（commit `1a97afe5e2`）两版均通过内核/完整镜像门禁。SKD849 于 2027-01-02 完成 UNI 路由测速，仍在软件转发：

- LAN3→LAN4 约 850.9 Mbps、LAN4→LAN3 约 850.9 Mbps，一个 CPU 核心达到 100%。
- `hw_cla_active: 1`，`flows_active: 2 added: 40 deleted: 38 failed: 0`，但 `hw_bytes_total: 0`。
- `cla_up_cnt: fwd=0 trap=194`，PP q0 队列达到 `8186564` 包；`flows_active` 只表示软件建流。
- 活跃条目 `hash=0x02c UP L3 v4 rule=0x0e in=2 out=3 ... bytes=0` 与 `hash=0x09d UP L3 v4 rule=0x12 in=3 out=2 ... bytes=0`。
- 已通过只读 CLA 窗口核实真实硬件 hash：`0x02c` 为 `w[0]=0x400004b4 w[14]=0x000e0000 w[16]=0x82d00007 w[17]=1`；`0x09d` 为 `w[0]=0x400006a4 w[14]=0x00120000 w[16]=0x89e00007 w[17]=1`。rule RAM `0x1c/0x24`，首字均为 `0x0016a492`。

因此 `444` 的入口归属修复有效，`445` 也确实下发了硬件表；失败仅可归结为转发链路未命中或出口/action 契约不成立，不能称修好。实机还给出 PCP=0、无 VLAN/PPPoE，后续 OEM 对照只覆盖这一精确场景。

## 6. OEM SDK 的 LAN→LAN 出口契约与 `oemuni` 候选

这次不再沿用旧 ZWRT 的位域等价推导，改查真正调用 `cla_set_L3_fast_rule_table` 的原厂 SDK 实现。证据源为 `/home/work/tmp/skd849-rootfs/kmodule/tm.ko`，反汇编注释保存在 `/home/work/tmp/skd849-zte-fast-l3-add.txt`、`skd849-tm-get-fastHashRule.txt`、`skd849-tm-acl-fast-add-v4v6.txt`、`skd849-tm-acl-fast-add.txt`。

1. `zte_api_fast_l3_session_add` @ `0x7bde8–0x7be64`：UNI→UNI 时把 forward 输入的逻辑 UNI 4–7 归一到 6，标记为 `0x8006`；日志明确为 `lan to lan.gemport`。
2. `tm_acl_get_fastHashRule` @ `0x6a078`：先清 `0x8000`；`.rodata+0x1e58` 跳转表字节 `[24,0,2,4,6,8,10,...]` 以 `0x6a098` 为基址，逻辑 6 命中 `0x6a0c0`，得到 **raw `gemport_uni=7`**。`0x6a05c` 的 `bfi w0,w20,#14,#16` 将其写入 `w[0][14..29]`。
3. 所以不能直接照抄 `0x8006` 到 raw 表项；它是 session 的逻辑标记，不是最终的 16 位硬件字段。
4. 当前零 VLAN、零 PCP、零 PPPoE 的有线 UNI 路径中，生成的 tcont/queue 字段保持零。固定字段及 action 由 `0x69e3c–0x69f74` 形成；原始 bridge mid 为零，VLAN mode/prio 零时 L3 selector 仍为 5，匹配当前 per-ingress layout。
5. OEM 生成的 raw hash key 依次是无符号优先级、DIP、SIP、DPORT、SPORT、TCP/IP mask、IPv6 扩展字段。当前驱动采用相同 SIP/DIP 与端口顺序，IPv4 扩展为零；没有依据进行 src/dst 对调。
6. `446-zx279131-pp-offload-oem-uni-egress.patch` 仅在原来的非桥接、物理 LAN→LAN 范围内使用 `dir=UP`、`gem_field=7`、`tcont_field=0`、`queue_field=0`，保留每口 BIND、per-ingress selector、现有 L3 action 和 `w[16]` 的 `3/7`。未改任何全局寄存器。

已确认范围：不承载 Wi-Fi/IDM、桥接 L2 或 PON 业务，也不声称找齐整个原厂 SDK。它是真实 OEM session→hash rule 局部链路的待验证候选；后续交换层如何按新 DA 完成物理出口仍需实机证明。成功条件仍是双向硬件字节增长、`hw_bytes_total` 非零、q0/PP 计数和 CPU 降低，以及 LuCI/L2 不退化。

## 7. `oemuni-r1` 双机交付记录（待实机认证）

提交：`7e05b82f6b07ff647f9980fe56ab1aae4735ae15`，已推 Gitea/GitHub `zwrt-mainline`。SKD849、SKD848 各自执行 `make target/linux/compile -j50` 和 `make -j50`，日志 `ALL_BUILD_OK 2027-01-02-09-00-39`；实际编译源已含 `ctx->in_port = bind_port`、`in_port = ctx->in_port`、`gem_field = 7U` 和 UNI tcont/queue 零值，对象 `zx279131_pp_offload.o` 为 334984 字节。两机 HTTP 均为 200；Windows 调试机下载 SHA256 也与源文件一致。

- SKD849：`47769887` 字节，SHA256 `1d7482fbd6370edc0cebe966c12da0bd326dd66b341c1c3145ed0acec0d39f42`；调试机 `D:\tftp32\zwrt-zx279131-skd849-oemuni-r1.bin`。
- SKD848：`47769887` 字节，SHA256 `152eb694406ea0b37372357c4fff1ab762f4e4133e4215a86cd41402d5c3a131`；调试机 `D:\tftp32\zwrt-zx279131-skd848-oemuni-r1.bin`。
- 发布路径：`/home/work/firmware/zx27913x/{skd848,skd849}/sysupgrade/2027-01-02-09-00-39/`；HTTP 基址 `http://10.16.1.10:8090/zx27913x/`。

预计两向 UNI 新 hash 的 `w[0]` 均为 `0x400004b4`（gem=7）。若硬件字节仍为 0，应继续核查 hash key、方向、valid/action 和后续交换层交接，不能把 `w[16]` 的 `3/7` 当作盲改目标。

## 8. 不再重复的旧路

- 不再用单个 `CFG0/CFG1/OTH_IDX/BRG/ISOLATE` 值替换来“试出”L2/L3；2026-12-29 至 30 日已有多次断网或无卸载效果的实机否定记录。
- 不把 SKD848/SKD849/F7610M 的不同构建常量互相照抄；跨设备只共用经指令级证明的寄存器语义和动态参数推导。
- 不把 PonWrt 的 PON↔UNI 双 bank 编码直接用于 UNI↔UNI；源码当前明确在该方向返回 `-EOPNOTSUPP`。
- `445` 采用的 ZWRT `tcont=in_port / queue=out_port / gem=0` 直接出口编码已被实机零转发否定，不再继续叠加该方向的小幅试值。
- 不根据编译日期猜运行版本；必须查新代码标记、符号和实机行为。2027-01-01 设备编译日期未变，但日志已经证明 `8ab73f6be1` 在运行。

## 9. 权威参考资料

- 本仓库 git 历史及 `docs/SKD848-development-log.md`。
- PonWrt `docs/SKD849-OEM-HWACCEL-REBUILD.md`：原厂 BRG/CLA/IDM 反编译记录，含历史更正。
- PonWrt `docs/SKD849-PP-COMPAT-AUDIT.md`：上游与 OEM 路径的兼容性审计。
- PonWrt `docs/SKD849-ZWRT-SINGLEBANK-AUDIT.md`：双 bank 与旧 ZWRT 单 bank 的源码级差异。
- 原厂模块：开发机 `/home/work/tmp/skd849-rootfs/kmodule/`、`/home/work/zx21973x/temp/a_backup/skd848/kmodule/`、`/home/work/tmp/f7610m-re/`。
