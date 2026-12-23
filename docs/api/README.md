# API 参考

[Mod 作者指南](../modding/README.md)

这里只放可以从源码机械生成并校验的参考资料，不放教程、编程模型或约束说明——那些留在 [modding 指南](../modding/README.md)里，并从这里反向链接回去。

## 现有内容

- [Lua 运行时 API 参考](lua-runtime.md)：`game`、`jass`、`selection`、`war3`、玩家对象、以及 Session factory 收到的 `ctx` 参数。由 [`tools/gen-api-reference.py`](../../tools/gen-api-reference.py) 对 `src/lua/lua_mods.cpp` 里 `Vm::Load` 的注册语句做结构匹配生成；人工只维护 [`lua-runtime.json`](lua-runtime.json) 里每条的签名和一句话说明。

## 修改方法

1. 改 `docs/api/lua-runtime.json`（新增/修改签名或说明文字）。
2. 运行 `python tools/gen-api-reference.py` 重新生成 `lua-runtime.md`。
3. 提交前运行 `python tools/gen-api-reference.py --check` 确认两边一致；源码新增了注册但 json 没跟上、或 json 里有源码已不存在的名字，都会非零退出并报出具体名字。

不要手改 `lua-runtime.md`，下一次生成会覆盖掉。

## 还不在这里的内容

`data.*` 和 `objects.*`（物编单位/技能字段读写）按 SLK schema 动态反射，不是一组固定函数名，机械提取的性价比低，继续以叙述方式写在 [docs/modding/objects.md](../modding/objects.md)。如果以后要给它们也做类似的参考页，大概率需要从 `data.schema.<目录>:fields()` 在游戏里跑出来的结果生成，而不是单纯解析 C++ 源码——这个留给后续评估。
