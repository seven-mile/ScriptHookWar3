# Classic 客户端版本适配

新增客户端从 [GameBuild](../../src/engine/classic/build.h) 和 [builds.inc](../../src/engine/classic/builds.inc) 开始。前者定义字段与共用布局，后者是填写版本数据的唯一入口。先选架构，再添加一条完整映像描述。由 [Adapter](../../src/engine/classic/adapter.cpp) 一次选定构建。业务代码不再用时间戳、位宽或版本号二次查表。

## x64 的 Session 对照

1.31.1 与 3.0.1 共用 VM 选择、native 参数转换、符号查询、代码表和回调分派。适配时分开检查三组坐标。以下数值均为十六进制字节偏移。

| 所属对象与成员 | 1.31.1 | 3.0.1 |
|---|---|---|
| Manager 的 VM 数量 | 110 | e8 |
| Manager 的执行栈深度 | 28 | 20 |
| VM 的符号、脚本实例、字符串池、代码表 | 4898 / 48a0 / 48e0 / 4908 | 4860 / 4868 / 48a8 / 48d0 |

同一 VM 内四项一起移动，Manager 的两项各自不同。隐藏参数 U 取执行栈顶的脚本实例。只验证 Player 调用无法覆盖这条路径。离线工具从同一 Manager 的栈顶访问恢复深度，结合相邻字典的正反查询检查代码表。启动期样本可能缺少字符串和代码表函数，应对照实际进图并触发回调后的样本。空结果不能证明 ABI 改变。

Reforged 在消息线程上等待世界帧函数可见，再校验虚表槽和函数前缀并一次安装。没有沿用 1.31 的独立时钟写入调用点。Agent 类别虚槽从 7 变到 8，启动时部分辅助函数尚不可见，改在 VM 就绪后以两位玩家验证句柄、对象、类别和玩家编号的往返。版本表只声明已验证的能力，未接入物编时从目录建立 Session 包计划。

消息定时器每 100 ms 尝试一次只读校验。间隔决定菜单里的检查频率，不保证赶上载图事件。世界帧和 JASS 等入口同时符合版本表时才停止定时器并尝试安装一次。校验一直不匹配时不会安装。安装失败也不会反复挂钩。

`SessionFeatures` 只用于内部注册，由选中的版本表推导。当前六个完整客户端的组件入口成组提供，编译期检查各组件的关键入口与 Agent 能力链解析入口是否同时存在。运行时仍须校验实际调用关系。Lua 的 `sessionMembers` 依赖 VM 和 Agent 基础操作，`instanceMembers` 额外依赖组件布局。两组都属于同一份公开 API。

## 从证据到字段

先按[离线工具说明](../../tools/README.md)保存目标客户端的观察结果。保留输入文件摘要、架构和候选依据。函数、全局变量和调用点使用模块 RVA。成员偏移默认按字节，带 Word 的字段按指针宽度，Slot 表示虚表下标。不要把文件偏移或运行时绝对地址填进表。

| 要填写的字段 | 候选来源 | 合入前再确认 |
| --- | --- | --- |
| image、identity、update、frameAnchor、reset | [inspect-port](../../tools/inspect-port.py) 查看映像与类型，[abi-evidence](../../tools/abi-evidence.py) 查看 frame，[abi-graphs](../../tools/abi-graphs.py) 对照时钟写入 | 核对时钟调用目标或虚表槽指向的函数以及入口前缀，验证连续开局、退出和读档 |
| getInstance、lookupNative、jass、vmCount、vmCode、internCode、resolveCode | abi-evidence 的基础候选和 abi-graphs 的 VM 写入、双向字典证据 | 核对字符串池索引、脚本上下文及 code 存读两端。区分内联和独立入口 |
| agents | 从 SaveAgentHandle 的第二次对象解析向下找。没有该 native 时看 GetWidgetLife 的类型检查之前。核对[版本差异、槽位和代次](classic.md#句柄身份) | helperCall 和 call 是相对调用方起点的位移。castCall 仅用于内联变体。验证槽 7 类标识、宽类型先返回、跨类型复用和失效拒绝 |
| selection | 从 FirstOfGroup 核对反向句柄转换和旧版管理器。玩家解析复用 agents | 验证 Tab 焦点、平铺顺序和地面物品点击 |
| objects、source | abi-graphs 的 source.* 和 SLK 所有者析构。共享 TXT 另看 [abi-runtime](../../tools/abi-runtime.py) 调用的 [abi-txt](../../tools/abi-txt.py) | 用调用者确认参数、返回值与释放责任。复制构造和内联 retain 分别记录。核对地图规则层、已有自定义物编和资源读取 |
| view | 从各家族文件加载、Reader 绑定和 Metadata 使用处交叉确认 | 同一 World 对比原生根、替换根和还原根，验证两次换源之间延迟重建仍读到当前值 |
| definitions | Win32 的 unitTypes.table、unitTypes.hash 可作为单位表线索。其余从原生构造、查询和析构配对 | 核对池链表、析构槽和五张 SLK 的绑定顺序。用独立客户端测试，禁止将单位表候选直接套到技能表 |
| publication | 沿显示遍历、行查询和路径注册核对直接调用。沿 Profile 查询和清表析构确认存储方式 | 记录三处调用**返回地址**及目标。独立确认各家族的查询入口、Profile 析构、技能到 Profile 的指针 |

工具不生成可直接安装的描述符。图规则主要扩展 Win32，运行时观察只能补充可见性。空候选、多候选或同一调用的重复证据都不足以启用能力。尤其是 view、definitions 和 publication 仍需要人工确认。新布局如果只是偏移变化，修改版本数据。遇到新的所有权或调用约定，再为对应操作增加实现。

## 能力与所有权

- 开局物编使用必需的 objects 和 source。保持这两者的校验，即使尚未接入运行期换源。
- `GameBuild::view` 缺省时，[发布入口](../../src/engine/classic/objects/loader.cpp)直接拒绝。Owner 来自管理器表，Reader 和 Metadata 由全局槽持有。六端均有三个 Owner、三个 Reader 和两个 Metadata。[视图实现](../../src/engine/classic/objects/source_view.cpp)检查原生文件虚表及 Metadata 归属。Owner 的前两个字保留原值，后两个字指向文件和 Metadata。
- [运行期发布](publication.md)要求 view、definitions、publication 齐备。缺任一项时在准备候选和安装过滤器之前拒绝。Profile 使用池的客户端填 `ProfilePools`，载荷内嵌在映射节点的客户端填 `InlineProfiles` 并提供构造、析构信息。存储方式独立于 TXT 的所有权，不能根据位宽推断。
- 共用的原生对象存储容量写在布局类型中。新增版本须检查构造写入范围和对齐，检查非释放析构的参数。当前容量只覆盖已验证样本。

### 普通技能与永久计数

以 UnitMakeAbilityPermanent 为锚点。六端都先按单位和物编 ID 查找实例，再对 ID 后的 32 位有符号字段直接加一或减一。Win32 观察到 +0x38，x64 为 +0x5c。原生在零上也能减出负数。适配时确认两个分支都没有通知或其他写入，再用重复增加、跨变身撤销和读档核对该字段。框架按确切 Agent 写入，限制在非负范围内。

添加和移除沿用 UnitAddAbility 与 UnitRemoveAbility。前者返回成功后重新检查宿主代次和能力链，后者调用前检查成员关系和 ID 唯一性。共享的 [baseId](../../src/objects/source.cpp) 解析原型时，实例操作只查已发布的层，物编代理仍读所在事务的草稿。

### 技能等级与法术状态

从 GetUnitAbilityLevel 的末尾读取零基等级偏移，和 SetUnitAbilityLevel 的升级、降级循环互证。设置等级走游戏入口，限定同 ID 唯一，调用后校验 Agent 代次和实际等级。不要直接写等级字段。

[SpellLayout](../../src/engine/classic/build.h) 每端只需一个剩余时间 getter RVA 和几个虚槽。定位 CAbilitySpell 的 `0x200` 状态检查和计时器剩余时间调用，区分紧邻的比例 getter。以启动计时事件 `0xd01be` 和相邻的结束操作定位启动槽。1.31 可用 BlzGetUnitAbilityCooldownRemaining、BlzEndUnitAbilityCooldown 的调用点交叉确认。正式实现不依赖 Blz 注册。

- 在六端的 Agent 样本中，剩余时间槽指向同一实现的类型分别有 268、272、272、272、274、274 个。1.24e 到 1.31 的这些类型与已恢复的 CAbilitySpell 派生集吻合。1.20e 没有等价的完整继承证据。运行时只对匹配该入口的能力分派后续虚调用。
- 核对剩余时间槽后第 4 槽接收输出地址和零基等级，启动槽后第 1 槽结束冷却，第 12 槽返回当前耗魔。部分子类会覆写这些操作，不能把基础实现地址直接当作所有子类的入口。
- 1.20e 至 1.27a 的水元素耗魔和时长查询走共享等级行。1.29.2 的 188/189 槽能复制私有记录，冷却按值传。实测能影响实际施法，但随后原地读档在地图物编加载后未完成。改用原版技能并省去变身与二次发布也复现了超时。去掉私有写入，其余完整流程通过。尚未定位加载内部原因，保留关闭。
- 1.31.1 两端的 194/195 槽按当前等级写入私有定义，冷却传地址。测得一级首次写入后，重新发布二级耗魔 73 → 82，原实例仍为 73，共享实例跟随新定义。私有写入不会自动合并后续物编变更。这两个槽仅作为研究记录。

### 技能实例定义

集中维护 [GameBuild::VariantLayout](../../src/engine/classic/build.h) 与 [builds.inc](../../src/engine/classic/builds.inc)。从已知 Definition lookup 的 miss 路径找 `build`。六个样本中，其首个直接调用指向已知对象 hash，第二个指向 `insert`。核对调用的确使用技能表，分配时调用表虚槽 1，释放时用虚槽 0。检查 [私有构造](../../src/engine/classic/objects/variant_native.cpp) 的单次重定向和原表命中，不能仅凭调用顺序准入。

**单项授予。** 从穿戴循环调用能力工厂的前后找到 `grantOps.begin/end`，最后一个工厂参数是从 0 开始的背包格号。沿卸装循环确认 `detach` 接收单位和具体 Ability。沿自动授予前的权限分支确认 `canUse` 接收 Inventory、实数输出和从 0 开始的技能等级。重授予显式传入声明下标，避免按 ID 猜测空洞。1.31 验证记录数组及其尾部计数的存读档，独立测试 Blz 文本未命中时数组已经缩短的情况。

**物品授予列表。** `InventoryLayout` 中有两种路径。对没有独立声明的客户端，从 CItem 初始化函数和反序列化虚槽 15 确认 `createItem`、`loadItem`，沿穿戴循环回溯到读取能力文本的调用点 `wearText`。核对 ECX 是字符串对象、EDI 是该物品，并验证返回文本的借用期覆盖原生解析循环。不要把特殊物品换型的调用点当成普通穿戴。对持有声明的客户端，从 BlzItemRemoveAbility 跟到 `removeGrant`，确认按 ID 删除首个匹配项、末项整体搬移和计数递减。验证地面与穿戴两种状态，尤其要在没有中间查询时删除再添加同类型。

**物品授予工厂。** 从物品穿戴循环沿写回每个能力链接的返回值追溯到公共工厂。用物品身份、技能 ID、返回的能力身份和声明序号交叉校验。普通技能和未定制装备应仍能走原路径。`AbilityFactoryLayout.create` 记录工厂入口，`definitionReturn` 记录工厂内首次目标 Definition 查询的返回地址，两者均为 RVA。后者不等于物品穿戴循环调用工厂的返回地址。查表入口复用 `definitions->ability`，调用约定复用 `stackGlobals`。首个匹配查询可见私有行，初始化期间还要提供对应的 Reader。嵌套构造从公开根重新开始。

用[词缀用例](../../tests/clients/affixes.lua)验证首次穿戴同 ID 三槽和二次穿戴。若 19、31、43 变为 6、31、43，先确认公共行在借用私有 Reader 前已建立。若能力定义读回正确但初始贡献不对，核查源路由。若日志出现 `grant factory missed definition lookup`，检查返回位置及该版本有无内联，不能仅凭工厂返回非空就认定接入成功。

- `stackId` 描述 Builder 的 ID 传参。前三端通过 ECX，1.29 和 1.31 x86 由调用方清栈，x64 用统一调用约定。
- `taggedEnd` 从原生空桶初始化恢复。1.31 把链表头地址低位置一，早期版本按位取反。桶的存储地址必须固定。
- 从耗魔 getter 找读取公开定义的缓存槽，x86 为 +0x54，x64 为 +0x78。`nativeCopy` 表示先检查其后一个指针宽度的私有槽，1.29 起存在。框架只写公开缓存槽，拒绝已有的原生副本。
- 用[实例回归](../../tests/clients/ability-definition.lua)检查同类隔离、读档重连和剩余冷却。无需维护各等级记录的内存布局或升级实现地址。

### 单位类型转换

从熊形态、乌鸦形态等变身技能的共用调用点核对 [changeType](../../src/engine/classic/builds.inc)。六端共用[一个操作](../../src/engine/classic/unit.h)，无需额外的单位字段偏移。核对 this 后的十个参数，依次为目标 ID、原生记账掩码、生命和魔法更新开关、两种资源的当前值策略、模型缩放开关、普通技能列表开关、可选上下文和末尾标志。保留实测的 0x522、空上下文和末尾 0。单看入口可执行不能验证这些含义。

入口无返回值。调用前核对已发布类型，调用后重新解析 Agent 代次并检查 GetUnitTypeId。移植时对照[转换测试](../../tests/clients/change-type.lua)和正常新建单位，观察资源、技能移除、装备贡献及存读档。角鹰兽合体可产生第三个实例，不能用它推断原地转换契约。

### 物编版本判定

从 Ability Factory 的 Definition 查询返回点向后看，找到按能力类分派前读取版本值并检查的调用。沿交叉引用核对 Unit 和 Item 的 Definition Builder 也使用同一判定。将入口和 ABI 填入 `DefinitionLayout::acceptsVersion` 和 `ruleAbi`。检查函数读取当前 World 的模式，参数是对象的版本列。早期三端用 ECX 传参并返回整数，1.29 用栈传参并返回整数，1.31 返回布尔值。确认输入值域后再调用，原生函数不会完整检查下标。

用[规则集对照包](../../tests/clients/ruleset)分别验证 RoC 和 TFT。以对局中的 `VersionGet` 记录模式，同一张地图在不同启动方式下可能有不同结果。

### 发布调用约定

在 [builds.inc](../../src/engine/classic/builds.inc) 分开填写各项。核对调用点的寄存器、栈参数和清栈方。x64 使用统一调用约定，仍要核对参数个数。

| 绑定 | 1.20e、1.24e、1.27a | 1.29.2 | 1.31 两端 |
|---|---|---|---|
| `SourceBindings::sheets` | Fastcall | Cdecl | CdeclPathOnly |
| `PublicationLayout::globals` | Fastcall | Cdecl | Cdecl |
| `PublicationLayout::pathAbi` | Fastcall4 | Cdecl4 | Cdecl5 |
| `ItemLayout::call` | Fastcall，1.24e 为 EaxEsi | Cdecl | Cdecl |

[SLK 打开入口](../../src/engine/classic/objects/map_host.cpp)由初次读取和重建共用。检查是否还要传路径以外的第二个参数。`globals` 只管显示阶段、按 ID 取记录和单位构造，六端这几处调用约定一致地分组。移植时逐项核对，出现分歧再拆分。[寻路纹理入口](../../src/engine/classic/objects/publication_native.cpp)单独检查是否有第五个参数，不能从 TXT 共享所有权或 Profile 存储方式推断签名。

[UnitUiRow](../../src/engine/classic/objects/publication_native.cpp) 封装 UnitUI 查询的临时行。现有六端使用三个指针宽的字作缓冲。移植时核对取行、取键和释放三处调用的参数、存储大小和对齐。键文本只借用到释放前，转换为[引擎 rawcode](../../src/objects/rawcode.h) 后才能带出。稀疏定位沿用这三个入口，不要求额外的绑定循环地址。用[建筑用例](../../tests/clients/publication-rows.lua)验证插入重排和混合回退。

## 扩展可编辑对象种类

[对象种类表](../../src/objects/database.h)只列出可以实际读写的种类。可破坏物目前能发现元数据，尚未接入读写。添加一种对象时依次检查以下边界。

1. 在 Kind 末尾、Count 前追加枚举，再按相同顺序填写 families。已有编号用于 Lua 桥接，保留原顺序。声明文件后缀、主表、元数据、Profile 来源、字段编码和动态 ID 前缀。[地图文件](../../src/objects/map_wire.h)按编码决定是否读写等级与列，不能从“是不是技能”推断。不同文件格式需要独立验证。
2. 在 [Source](../../src/objects/source.cpp) 接入实际表、默认值和引用语义，检查专属字段规则和 [Lua 模型](../../src/lua/object_model.inc)。能解析元数据不代表可以沿用技能的等级或单位的 Profile 查询。
3. 核对 `GameBuild::Assembly::category`。原生工厂读取 Owner 第二个指针字的低 32 位选择物编文件。单位 0、技能 4、物品 1、科技 6 是六端共用的游戏编号，与框架 Kind 序号和加载顺序无关。私有装配用该编号请求文件，真实装配用它识别交付目标。在每个构建填入 objects.files 和已启用 view 的各列。列按 families 排列，缺少非零入口会在编译时失败。开局等待所有文件交付。用 inspect-port.py 的 CCustomItemData 和 .w3t 扩展名候选核对物品 File，再对照实际装配。六端核对中，1.20e 只命中扩展名，1.24e 至 1.29.2 两者都命中，1.31.1 双架构只命中 RTTI。核对每个家族的 Reader、Owner 和 Metadata 换源入口。若某客户端没有这种原生加载过程，先处理该客户端的支持范围，不能填假地址或沿用其他种类的入口。
4. 先用同 rawcode 跨文件往返测试检查隔离，再在普通地图验证首次加载。同步验证换源、还原和读档。[发布阶段](../../src/engine/classic/objects/publication.cpp)和当前快照格式都在编译期核对家族集合。扩充快照时保留旧版段序和解码入口。

### 科技定位

从原生文件工厂的类别 6 核对 W3Q。Reader 构造关联 UpgradeData 和 upgradeid，Metadata 构造关联 UpgradeMetaData 和 ID。六个客户端都有独立的 Owner、Reader 和 Metadata。保持 Definition 表项为零，见 `hasGlobalDefinition`。验证时在注册前预查未知 ID，发布后读取名称、改名并分别让不同玩家研究。只检查 Lua 读回会漏掉缓存及玩家历史的差异。

### 物品重建的定位证据

从 ItemData 路径区分两个使用点。Reader 构造函数用于持续换源，地图初始化循环则创建临时数据库，逐行取 ID 并调用 Definition Builder。沿同一个 Builder 的另一个调用点找到按字符串键查询行、构造、释放行的顺序。将数据库构造、绑定虚槽、取行、释放行、Builder、计数地址和调用约定填入 `DefinitionLayout::item`。从 Builder 首次查表核对 `tables` 中的物品列，用物品等级查询交叉检查。

1.20e 和 1.27a 使用 fastcall。1.24e 将 ID 和数据库放入 EAX、ESI，行指针由调用方压栈、被调方弹出。1.29.2 和 1.31.1 按平台 C 调用约定传参。绑定槽独立记录。验证时同时检查真实 Owner 指向的 Metadata、按键读回的记录地址，以及重建前后物品计数。用[装备实验](../../tests/README.md#物品与商店)验证名称、价格和实际技能。

## 验收顺序

按[验收手册](../../tests/README.md)先构建对应位宽的普通插件，运行离线测试和普通地图回归。再单独构建换源测试版，核对同一局旧单位 6、新单位 600 和读档还原。共享 TXT 客户端另做交金与完整载图的对照。发布能力另跑[黄金英雄](../../tests/README.md#黄金英雄运行期发布)，逐端比较运行期变更和完整载图，检查撤销及读档。每项记录客户端、地图、构建宏、对照方式和未覆盖的行为。

[Adapter 契约](classic.md) · [物编源](objects.md)

## 战役与关卡装配

从 objects.caller 所在的单层工厂向上找连续两次调用该工厂的函数。确认它先清空 Owner，再依次请求 war3campaign 和 war3map，两者存在时合并到后者并析构前者。将函数和工厂 RVA 填入 assembly.entry 和 layer，两处 call 相对入口的偏移填入 firstCall 和 secondCall。安装前核对两处目标及原有文件读写链。

检查 Owner 前缀和两次虚调用。当前六端的类别在第二个指针字的低 32 位，File 在第三个字，通知槽为 3。确认工厂只需要类别，透传路径指针，并在文件加载成功后执行 WTS 处理。私有装配只屏蔽通知。工厂申请空 File 时通过私有路径指针标识一次空读。还需核对流模式 1 写出 v2、流虚槽 1 释放缓冲、File 槽 0 删除实例。用缺层、双层同名字段、不同 WTS 同编号和原地读档验证。

## 实例表现

从 SetUnitVertexColor 定位单位 ARGB 和重算虚槽，从物品的对应槽跟到 CItem 槽 65。六端重算槽均为换模型槽 + 11，下一槽取得位置对象。确认位置解算、环境采样的调用约定和物品类型记录颜色偏移，填入 `GameBuild::appearance`。1.31 x64 已内联类型查找和通道乘法。覆盖分支复用原生位置和环境采样，按每通道乘积除以 255 向下取整。未覆盖物品转发原函数。

从换模型函数跟踪 Sprite 保存的路径对象，确认其第 7 字（从 0 起）指向请求路径。核对 Sprite 的缩放槽 9/17，RGB 槽 12/20 和 alpha 槽 13/19。验收时给两件同类型药水只写不同 alpha，发布新类型 RGB，再给一件换模型、改 RGB。比较雾区与可见区、原地读档及删除。单位用 Agho 对照基础和实际 alpha。

## 变换与动画

从 SetUnitAnimationByIndex 追到 Sprite 播放入口。在它访问第 8 个指针字的模型之后定位 count 和 describe。旧三版 count 使用 thiscall，其余两个使用 fastcall。1.29 起使用栈参数或 Win64 ABI。核对序列描述中名称指针、毫秒时长、返回缓冲区大小，以及播放标志 0 和追加标志 2。播放函数先分配队列元素再检查索引，必须在入口外校验。Sprite 槽 16 能返回负哨兵，不可当作当前模型序列索引。

从 SetUnitTimeScale 取 unitRate，核对有移动组件时仅写基础倍率。物品写槽 10，实际倍率读槽 18。单位 Sprite 的槽 7、6 分别清除位置和旋转控制器的回调、上下文及时间参数，然后调用控制器槽 3。只调用槽 3 会在下一次更新被覆盖。读位置与矩阵用槽 15、14。

在移动单位创建后按 `GameBuild::AnimationLayout::Channel` 读取控制器内从零起算的第 4、5、6 个指针字，核对回调地址、所属单位地址和零浮点参数。交叉引用两个回调，在检查 Move 的分支找通道 1 和 4 的注册函数。保留有类型的两个入口，部分版本向公共实现额外传递不同类型编号。跟随恢复只复用当前单位与版本绑定，不跨帧保存裸指针。用无 Move 的塔、未编辑的步兵和同一镜头下固定再恢复的步兵对照，验证实际移动与伤害。

## 挂点和原生特效

从 `AddSpecialEffectTarget` 识别标签编码、挂点查找和创建，再从 `CEffectImage` 的读档恢复路径交叉确认重挂。填 `GameBuild::attachment` 的 resolve、create、rebind 与调用约定。三个早期 x86 客户端为 fastcall，1.29 和 1.31 使用普通参数顺序。标签编码逐字节左移后追加，最多四字节，短标签不在尾部补零。

- resolve 接收目标 Sprite、标签数组、数量和模式 0，返回模型内编号，负数表示未解析。create 接收目标 Agent、模型路径、编号、0 和标签数组及数量。用游戏返回的特效转换 JASS 句柄，校验目标代次、父 Sprite 和编号。
- 只有 `CEffectImage`（`+EIm`）使用这里的目标布局。标签从 x86 +0x50、x64 +0x88 开始，数量在前一个 DWORD，十个标签之后为目标 Agent 的八字节身份。`CEffectImagePos`（`+EIP`）可以做父对象，不按这个布局读目标。
- rebind 使用父 Sprite、保存的标签与数量、子 Sprite 和模式 0。复用读档时的局部操作，避免重跑整个恢复虚函数。父指针位于子 Sprite 的偏移 9 × 指针宽度，编号为偏移 10 × 指针宽度 + 6 的有符号短整数。仅保留父指针不足以说明还在跟随。
- 六端对照中，步兵换骑士模型再转为火枪手，头顶编号依次为 8、1、9，右手为 2、12、3。数值只用于核对这组三个模型。1.24e 与 1.31 x64 对照组省略重挂时，旧头顶特效坐标停止变化，编号仍为 8，读档后变成 9 并恢复跟随。六端重挂组在读档后都能按原 Agent 身份找回父子特效，子特效指向重建后的父 Sprite，随移动改变坐标。移除单位后第一层父指针清空，第二层仍指向第一层。

## 生命、魔法和限时恢复

每个客户端在 `GameBuild::vitals` 填两个 CUnit 成员偏移、四个入口和属性解析调用约定。当前值与上限沿用 GetUnitState，当前值沿用 SetUnitState 的事件路径。以下槽号从零起算。

1. 从 GetUnitState 的生命分支跟到 CUnit 虚槽 75，和魔法分支对照取得两个 Float 包装。1.24e 的读取入口 0x477eb0 经 0x40770 找属性后端，0x497f70 求时间差，0x477c90 按速率外推并限幅。锚值不能当作当前值。包装内两个指针宽度之后是槽位与代次两个 32 位字。解析得到属性记录，不能走 Agent 身份解析。1.20e 的内联路径可对照带边界与代次检查的 0x87010。前三版用 fastcall，1.29 起用 cdecl。速率偏移在 x86 为 0x7c，在 x64 为 0xd4。
2. 从 CAbilityMaxLifeBonus 和 CAbilityMaxManaBonus 虚槽 41 的撤销操作定位两个上限增量入口。用装备、较新版 BlzSetUnitMax 系列、SetHeroStr/Int 的永久分支分别核对模式 1、0、2。不要复用转型的四种策略枚举。六端模式 3 都会把魔法上限增量算两次。
3. 取使用两个 Float 成员的调用目标交集，沿包装虚槽 5 核实限时 Modifier。x86 由栈清理大小 0x0c 排除 0x18 的 Listener，x64 核对是否另取栈参数。调用方仅释放返回的临时包装引用，计数归零走虚槽 0。虚槽 2 会主动取消关系。游戏负责保存、恢复及到期移除，插件无需每帧轮询。

移植时用 [vitals.lua](../../tests/clients/vitals.lua) 同时检查速率、当前值、死亡标志和读档后到期。力量变化后的即时速率可能仍含旧关系，记录即时值，再验证稳定值。

## 英雄三围与等级

每端只维护 `HeroLayout` 中的 CUnit 英雄槽和 CAbilityHero 的三个成长偏移。通过 GetHeroStr、GetHeroAgi、GetHeroInt 的共同取址路径确认槽位，交叉检查 `AHer` 与反向 owner。跟随等级参与的浮点乘法辨别三个成长系数。不要假定成员按力敏智排列。更换版本时用不同主属性的英雄验证成长和武器伤害。

- 原生 GetHero 系列的布尔参数区分基础和合计。1.24e 以 0x2782d0 为线索，排除加成时会枚举能力并扣除贡献。力量、敏捷和智力的内部存储形式有差异，直接读成员不能得到这两种语义。
- 在 1.24e 跟随 SetHeroStr 经 0x278470 到 0x20ac70，和 CAbilityAttributeBonus 虚槽 41 的撤销路径交叉核对。0x209b10 把布尔值映射到比例和差额两种容量策略。英雄属性写入通过已有的 native 表调用三种 setter，不用绑定内部增量函数，也不手动补算生命、魔法、伤害、攻速和护甲。
- SetHeroLevel 不能替代 UnitStripHeroLevel。降级传减少的级数。SetHeroXP 在 1.24e 与 1.31 x64 对照中连同级内从 555 降到 520 都被忽略，因此 Lua 明确拒绝降低经验。升级事件可能同步执行脚本，操作后不可继续解引用此前借用的组件指针。

## 生产队列

`QueueLayout` 只记录 `Aque` 内的首个 rawcode 偏移、原生剩余时间查询和指定位置取消入口。用两种训练夹一项研究对照入队、取消和完成。三列依次是 rawcode、带代次的引用记录和参数，每列前有长度，六端都是 7。空位的 rawcode 为 0。引用记录的步长在两种架构上均为 12。再同时复活两个同类型英雄，对照引用和实际单位。复活也写入非零参数，不能仅凭这一列推断研究等级。

核对计时时暂停生产者，确认剩余值冻结、恢复后递减。取消入口使用从零起算的位置，普通生产与复活传不同标志。核对中间位置退款、取消回调内跨建筑撤单和队首推进。调用过程中可以同步进入脚本，返回后不再访问先前借用的组件。读档时直接从游戏恢复的队列重新解析，不额外持久化条目。

## 地图 JASS 输入

[构建表](../../src/engine/classic/builds.inc)的 scriptReader 记录入口 RVA、读取方式、全局表、当前路径和下一项游标相对编译上下文的偏移，以及入口前四个字节。前缀只用于检测明显的地址不匹配。移植时确认 [Reader](../../src/engine/classic/jass/compiler.cpp) 在最后一段源码没有换行、以注释结尾时也能接续，并且仍能从原生全局表读到最后一个函数。NextSource 接收上下文，NextBuffer 接收扫描器，其首个指针指向上下文。

用 common.j 的 Player、unit，Blizzard.j 的 DoNothing 和地图自己的全局量验证声明类别。用函数局部同名和全局同名做相反的对照。原生表内的节点链接以指针宽度为单位，声明标签在两个架构上都是 32 位。最后按[多包测试](../../tests/README.md#包内-jass-源文件)核对真实 VM、初始化次数和恢复顺序。仅观察到 Reader 被调用不足以确认兼容。
