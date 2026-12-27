# Classic ABI 离线工具

这些工具只读取本地客户端文件，输出候选证据。插件启动不调用 Python，也不接受脚本自动修改描述符。使用 Python 3.10+ 和 Capstone 5。不要把客户端、快照或含本地路径的原始输出提交到仓库。

```powershell
python tools/inspect-port.py "$client" > image.json
python tools/abi-evidence.py "$client" > evidence.json
python tools/abi-graphs.py "$client" > candidates.json
```

`$client` 是待核对的 Game.dll 或 Warcraft III.exe。inspect-port 提供 PE、类型及 native 注册概览。abi-evidence 提取不读取项目描述符的调用与布局候选。abi-graphs 使用已知样本校准过的规则聚合证据。输出可能包括旧研究需要的类型表候选，不能从字段名推断正式 API。

## 阅读结果

abi-graphs.py 接受一个或多个 PE 文件，每个文件输出一条记录。sha 标识输入，width 表示指针字节数，frame 保存候选虚表槽，candidates 按角色列出数值及依据。函数位置按 RVA 解读，布局项是偏移，不能把所有值都加到模块基址。保留多解和空缺，配合调用者、参数和读写行为复核。当前图关系扩展主要覆盖 Win32，Win64 也会输出基础证据。

## 对照运行时观察

已有配套代码观察时，可额外使用 `python tools/abi-runtime.py "$client" "$observation"` 对照静态与运行时可见性。它调用 abi-txt 的共享 TXT 查询规则。观察文件可以是首行用空格分隔的十六进制映像基址、时间戳、代码 RVA 和长度，后接匹配的代码字节；也可以是 Observation 支持的快照描述 JSON。严格匹配原始映像。没有观察时只运行前三步。

运行时对照输出中 disk 与 runtime 是两份映像上的相同规则，disk_extra 与 extra 是额外的指令证据。若只有运行时观察命中，先确认磁盘代码是否完整，再判断 ABI 有没有变化。

审核时记录每个候选的调用上下文、其他候选、独立对照与实机结果。看不到调用可能源自内联或可观察范围。多个匹配不应自动取第一项。规则在这些历史客户端上调整过，不能用已知样本命中率推断下一版本的可靠性。

[版本适配](../docs/design/porting.md) · [Adapter 契约](../docs/design/classic.md) · [验收](../tests/README.md)

## Studio 设备候选

[Studio E0](../docs/design/studio.md) 的探针使用同一套 Image 和 Capstone。对 1.20e 样本手动传入两个设备表 RVA，其他版本从 RTTI 查询。1.31 的指令比较使用含 PE 头、按 RVA 索引的同一客户端观察文件，工具检查架构、时间戳、映像大小和代码覆盖长度，输出观察文件 SHA-256 以便复核。

```powershell
python tools/studio-evidence.py "$client"
python tools/studio-evidence.py "$game120" --tables 0x70b338 0x70b3f8
python tools/studio-evidence.py "$client131" --view "$observation"
```

探针只比较槽 17、18，从各入口线性解码至首个返回、断点或 1024 字节上限。indirect 只列出指定候选位移，包含寄存器先取表项再调用的简单形式。不追踪分支、尾调用或对象类型，可能漏报和误报。普通 PE 导入、字符串和 RTTI 结果均不能证明后端已启用。
