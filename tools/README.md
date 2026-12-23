# Classic ABI 离线工具

这些工具只读取本地客户端文件，输出候选证据。插件启动不调用 Python，也不接受脚本自动修改描述符。使用 Python 3.10+ 和 Capstone 5。不要把客户端、快照或含本地路径的原始输出提交到仓库。

```powershell
python tools/inspect-port.py "$client" > image.json
python tools/abi-evidence.py "$client" > evidence.json
python tools/abi-graphs.py "$client" > candidates.json
```

`$client` 是待核对的 Game.dll 或 Warcraft III.exe。inspect-port 提供 PE、类型及 native 注册概览。abi-evidence 提取不读取项目描述符的调用与布局候选。abi-graphs 使用已知样本校准过的规则聚合证据。输出可能包括旧研究需要的类型表候选，不能从字段名推断正式 API。

已有配套代码观察时，可额外使用 `python tools/abi-runtime.py "$client" "$observation"` 对照静态与运行时可见性。它调用 abi-txt 的共享 TXT 查询规则。观察文件可以是首行用空格分隔的十六进制映像基址、时间戳、代码 RVA 和长度，后接匹配的代码字节；也可以是 Observation 支持的快照描述 JSON。严格匹配原始映像。没有观察时只运行前三步。

审核时记录每个候选的调用上下文、其他候选、独立对照与实机结果。看不到调用可能源自内联或可观察范围。多个匹配不应自动取第一项。规则在这些历史客户端上调整过，不能用已知样本命中率推断下一版本的可靠性。

[Adapter 契约](../docs/design/classic.md) · [验收](../tests/README.md)