#pragma once
#include "engine/classic/probe.h"

namespace classic::catalog {
  using namespace std::string_view_literals;

  // Exact client descriptors and additional per-image validation.
#ifndef _M_X64
  inline constexpr SourceBindings source120{
      SourceApi::Fastcall, SheetAbi::Fastcall, 0x416c0, 0x42d00, 0x707a54, 0x44fb0, 0xaf0a, 0x45210,
      0x46500, 0x465c0, 0x46460, 0x46170, 0x70d4f8,
      {0x1ab045, 0x5480, 0x114323, 0x1144fa, 0x11437b, 0x114494, 0x1144f3, 0x114401, 0x46412, 0x10e812}, 0x10e832, 46};
  inline constexpr SourceBindings source124{
      SourceApi::Fastcall, SheetAbi::Fastcall, 0x4cc290, 0x4ca830, 0x966b60, 0x4d23d0, 0x4c4ba0, 0x4d31c0,
      0x4d2c50, 0x4d1070, 0x4d2be0, 0x4d2bc0, 0x949838,
      {0x2a8775, 0x5d50, 0x30c1f3, 0x30c3c1, 0x30c219, 0x30c354, 0x30c3ba, 0x30c2ab, 0x30cc5a, 0x310bf2}, 0x310c12, 46};
  inline constexpr SourceBindings source127{
      SourceApi::Fastcall, SheetAbi::Fastcall, 0x17c020, 0x17bc30, 0x964548, 0x18ae80, 0x4f1a0, 0x18b1d0,
      0x18af20, 0x18af60, 0x18afa0, 0x1897b0, 0x9884b0,
      {0x66b8ca, 0x25ca0, 0x329ca3, 0x335dd9, 0x31f0bb, 0x335d74, 0x335dd2, 0x335cd5, 0x18afc0, 0x3336d2}, 0x3336f1, 46};
  inline constexpr SourceBindings source129{
      SourceApi::Cdecl, SheetAbi::Cdecl, 0x55d890, 0x55d410, 0xad5370,
      0x56a470, 0x68150, 0x56a9f0, 0x56a530,
      0x56a590, 0x56a5d0, 0x56a960, 0xa90170,
      {0x294f1a, 0x1cd00c, 0x1cfeb0, 0x1d000b, 0x1cfefb, 0x308046, 0x1d0005, 0x1c38cd, 0x14b464, 0x1cfee2}, 0x1cff08, 46};
#endif
#ifdef _M_X64
  inline constexpr SourceBindings source131{
      SourceApi::SharedDb, SheetAbi::CdeclPathOnly, 0x10da820, 0x10d9fb0, 0x1c71870,
      0x10e8460, 0x2d3b00, 0x10e95f0, 0x10e8930,
      0x10e8cf0, 0x10e8e60, 0x10e94a0, 0x20bc680,
      {0xd2a915, 0x2c196c, 0xcba14c, 0xcba159, 0xcb9016, 0xcba4c9, 0xcba5f7, 0xcb9b3b, 0xcb9d5c, 0xc0b5d5}, 0xc0b5da, 46, 0, 0xcb8ff6};
#else
  inline constexpr SourceBindings source131{
      SourceApi::SharedDb, SheetAbi::CdeclPathOnly, 0xefdbb0, 0xefd580, 0x18611f8,
      0xf09d60, 0x288bd0, 0xf0af30, 0xf0a0c0,
      0xf0a330, 0xf0a470, 0xf0ad20, 0x1ab17c0,
      {0xbc6319, 0x277713, 0xb648dd, 0xb64c60, 0xb63c3a, 0xb64b60, 0xb64c3f, 0xb6498c, 0xb645c9, 0xacbc36}, 0xacbc58, 46, 0x288b00, 0xb64c3a};
#endif
  // Supplemental evidence belongs to the exact image, independent of startup.
#ifdef _M_X64
  inline bool verify131(size_t base, const GameBuild& b) {
    const Probe p{base, b};
    return p.calls(0x1379446, 0x315090) && p.calls(0x1028060, b.reset) &&
           p.calls(0x10289f7, b.reset) && p.calls(0x13791b4, b.getInstance) &&
           p.matches(0x1028b60, "\x8b\x49\x08\xe9"sv) &&
           MemReadOffsetPtr<size_t>(base + 0x1028b64) == base + 0x13791a0 &&
           MemRead(base + 0x1c03a08 + 12 * sizeof(size_t)) == base + b.update;
  }
#else
  inline bool verify129(size_t base, const GameBuild& b) {
    const Probe p{base, b};
    return p.calls(0x4d2cc4, b.reverseInsert) && p.calls(0x4d2ccf, b.assignName);
  }
  inline bool verify131(size_t base, const GameBuild& b) {
    const Probe p{base, b};
    return p.calls(0x11576fc, b.reverseInsert) && p.calls(0x115770a, b.assignName) &&
        p.matches(0x1157707, "\x89\x70\x14"sv) &&
        p.matches(0x115a1be, "\x8b\x88\x60\x28\x00\x00"sv) &&
        p.matches(0x1151441, "\x8b\x48\x14\x8b\x40\x08\x8b\x4c\x88\xfc"sv) &&
        p.calls(0x114f43a, 0x2bfb70) &&
        p.calls(0xe5f523, b.reset) && p.calls(0xe5fd9a, b.reset) &&
        p.calls(0xe5fec9, 0x114f240) &&
        p.calls(0x114f245, b.getInstance) &&
        p.matches(0x11588e3, "\x8b\x89\x80\x28\x00\x00"sv) &&
        MemRead(base + 0x1825828 + 12 * 4) == base + b.update;
  }
#endif
  // Two weapon slots. Integer arrays have a 4-byte stride, FloatMini two pointers.
  inline constexpr WeaponLayout legacyWeapons{0x88, 0x94, 0xa0, 0xac, 0x158, 0x258, 0x1b0};
  inline constexpr WeaponLayout modernWeapons{0x8c, 0x98, 0xa4, 0xb0, 0x15c, 0x25c, 0x1b4};
  inline constexpr WeaponLayout wideWeapons{0xcc, 0xd8, 0xe4, 0xf0, 0x1e0, 0x398, 0x270};

  using Callback = GameBuild::Graphics::Callback;
  using Backend = GameBuild::Graphics::Backend;
  inline constexpr GameBuild builds[] = {
#ifdef _M_X64
    {
      .image = EngineImage::Main,
      .identity = client::reforged301,
      .getInstance = 0x198530, .lookupNative = 0x16c5e40, .lookupCall = 0x16c5e4e,
      .update = 0xfeb9e0, .frameAnchor = GameBuild::FrameSlot{0x27f0660 + 13 * sizeof(size_t)}, .reset = 0x16c55f0,
      .internCode = 0x16d0000, .codeName = 0x16d0160, .resolveCode = 0x16d8c10,
      .internCall = 0x16d2c63, .writeCodeCall = 0x16d4233, .readCodeCall = 0x16d20e3,
      .vmCode = 0x48d0, .vmSymbols = 0x4860, .internString = 0x16d4d80, .stringSite = 0x16c53cc,
      .hasTables = true,
      .handles = {.toHandle = 0xd22340},
      .agents = {.api = ResolverApi::Stack, .resolve = 0x9222b0, .tag = 0x18,
                 .classIdSlot = 8, .check = AgentLayout::Check::PlayerRoundTrip},
      .framePrefix = "\x48\x8b\xc4\x48\x89\x58\x10\x55\x56\x57"sv,
      .lookupPrefix = "\x40\x53\x48\x83\xec\x20\x48\x8b\xd9\xb9\x05"sv,
      .internPrefix = "\x48\x89\x74\x24\x18\x57\x48\x83\xec\x20"sv,
      .namePrefix = "\x4c\x8b\x89\xe8\x48\x00\x00"sv,
      .resolvePrefix = "\x48\x83\xec\x28\x48\x8b\x89\xc8\x48\x00\x00"sv,
      .vmCount = 0xe8, .stackGlobals = true,
      .jass = {.nativeName = 0x28, .pool = 0x48a8, .poolCount = 0, .byteBoolean = true,
               .scriptInstance = 0x4868, .scriptVtable = 0x2878890, .stackDepth = 0x20,
               .symbols = IndexedSymbols{.table = 0x10, .count = 0, .nodes = 8, .key = 0x28}},
      .startup = Startup::WorldFrame,
    },
    {
      .image = EngineImage::Main,
      .identity = {0x5cf873d1, 0x2647000},
      .getInstance = 0x314c60, .lookupNative = 0x1379c10, .lookupCall = 0x1379c1e,
      .update = 0xc73490, .frameAnchor = GameBuild::ClockCall{0xc73526, 0x10e5d30}, .reset = 0x1379420,
      .graphics = {0xee4110, 0x5c0, Callback::Submit, Backend::D3D9, "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x57"sv},
      .internCode = 0x13843a0, .codeName = 0x1384500, .resolveCode = 0x138c4e0,
      .internCall = 0x1387040, .writeCodeCall = 0x1388482, .readCodeCall = 0x13867e1,
      .vmCode = 0x4908, .vmSymbols = 0x4898, .internString = 0x1389340, .stringSite = 0x13791fc,
      .scriptReader = {0x1395d70, ScriptReaderAbi::NextBuffer, 0x50, 0x38, 0x10, 0x56415340},
      .hasTables = true,
      .combat = { 0x570, 0x1a37de8, 0x298, 0x2a0, wideWeapons,
                  0x43b4c0, 0x43b580, 0x43b480, 0x43b1c0, 0x23, 0x43cdf0, 0xd6efb0 },
      .movement = { 0x560, 0x1a36ea8, 0xb8, 0xc8, 0xd11b20, 0x42d2c0 },
      .vitals = { 0x200, 0x248, 0xd3bde0, 0xd70520, 0xf11670, 0x3547b0, false },
      .inventory = { 0x550, 0x8ac, 0x258, 50, 8, 32, 24, 0, 0, 0, 0xd1a1e0 },
      .grantOps = { 0xd10810, 0xd1fff0, 0xd1ca50, 0x3527b0 },
      .hero = { 0x558, 0x168, 0x188, 0x178 },
      .queue = { 0x110, 0xf114b0, 0x35bf90 },
      .ability = { 0x510, 0xf14a10, 0xf123c0, 0x350800, 0x3510b0, 0x350790, ActivationAbi::ExtraFlag },
      .spell = { 0x40ea10, 184, 275 },
      .variant = { 0x347910, 0x348fc0, true, true, true },
      .abilityFactory = { 0x4dbce0, 0x4dbd35 },
      .appearance = { 0xd13c20, 0xf14e90, 0xde9640, 0x6a4, 0x58, 0xb4, 19, 32, false },
      .animation = { 0x1074320, 0x1074350, 0x10e5680, 0x6c8,
                     { 0x120, 0xd09090, 0x10ebb30 }, { 0x1a8, 0xd09060, 0x10eb890 }, false },
      .attachment = { 0x10e4750, 0xd38890, 0x10e2fd0, false },
      .changeType = 0xd043d0,
      .selection = 0x90, .playerTechCount = 0x782840, .handles = { 0x27, 0xa03b70 },
      .agents = { ResolverApi::Stack, 0x7b6e50, 0x18, 0, 0x7bf490, 0x2f },
      .assembly = {0xd4a4c0, 0xd4a2a0, 0x40, 0x52},
      .objects = {0xd4a40f, 0xe406d0, 0xe444a0, 0xe0b8c0, 0x19d85d0, {0x1c1caa8, 0x1c1cb50, 0x1c1caf8, 0x1c1cbf8}, ReaderAbi::StackBool,
                  CascFiles{0x331aa0, 0x332330, 0x2d8030,
                            0xe0ba3c, 0xe0bad7, 0x3323a7, 0xe0bb06}},
      .framePrefix = "\x48\x8b\xc4\x55\x56\x57\x41\x56\x41\x57"sv,
      .lookupPrefix = "\x40\x53\x48\x83\xec\x20\x48\x8b\xd9\xb9\x05"sv,
      .internPrefix = "\x48\x89\x74\x24\x18\x57\x48\x83\xec\x20"sv,
      .namePrefix = "\x4c\x8b\x89\x20\x49\x00\x00"sv,
      .resolvePrefix = "\x48\x83\xec\x28\x48\x8b\x89\x00\x49\x00\x00"sv,
      .vmCount = 0x110, .stackGlobals = true,
      .jass = {.nativeName = 0x28, .pool = 0x48e0, .poolCount = 0, .byteBoolean = true, .scriptInstance = 0x48a0, .scriptVtable = 0x1c62748,
               .symbols = IndexedSymbols{.table = 0x10, .count = 0, .nodes = 8, .key = 0x28}},
      .source = &source131,
      .view = SourceViewLayout{40, {0x230, 0x338, 0x238, 0x340},
          {0x215a240, 0x215a288, 0x215a258, 0x215a298}, {0x215a2b0, 0x215a2c8, 0, 0x215a2d8},
          {0xe982c0, 0xe8beb0, 0xe906a0, 0xe9b1a0}, {0xe170e0, 0xe16d40, 0, 0xe17270}, 0xe3a7f0, 0xe3a770},
      .definitions = DefinitionLayout{{0x20bd9e0, 0x20b9b50, 0x20bd5b0}, 0x10d8e70, 0xdda160, 0xdddd50, 0xd26a20, 0x348970, 6, 0,
          {0xde4c20, 0xde57d0, 0xde52a0, 0xd15960, 0x2157540, ItemCall::Cdecl, 3}, 0x2d32b0, RuleAbi::CdeclBool},
      .publication = PublicationLayout{
          PublicationCall::Cdecl, PathAbi::Cdecl5,
          InlineProfiles{{0x20bc640, 0x20bc660}, {0xc03940, 0xc02f20}, 0xc05770},
          {0xc19a20, 0xc0b960}, 0xd34d90, 0xddd990, 0xddd7b0, 0xddcf70, 0xde17f0,
          0xd34dc9, 0xd34e63, 0xc1cb90, 0xde0e5f},
      .startup = Startup::MessageLoop, .verifyExtra = verify131,
    },
#else
    // 1.20e uses the Game.dll import thunk for War3.exe ordinal 497.
    {
      .image = EngineImage::GameDll,
      .identity = {0x448e538c, 0x924000},
      .getInstance = 0xae5c, .lookupNative = 0x69e010, .lookupCall = 0x69e021,
      .update = 0x179bf0, .frameAnchor = GameBuild::ClockCall{0x179c2d, 0x4dd90}, .reset = 0x69e820,
      .graphics = {0xd3000, 0x584, Callback::EndScene, Backend::D3D8, "\x8b\x81\x84\x05\x00\x00\x8b\x08\x50"sv},
      .internCode = 0x6ae2d0, .codeName = 0x6ae5e0, .resolveCode = 0x6b2fd0,
      .internCall = 0x6ae5b2, .writeCodeCall = 0x6aeacf, .readCodeCall = 0x6af29e,
      .vmCode = 0x2884, .vmSymbols = 0x2854, .internString = 0x6adc80, .stringSite = 0x69f13b,
      .scriptReader = {0x6aca00, ScriptReaderAbi::NextSource, 0x30, 0x9c, 0xa0, 0x008c818b},
      .hasTables = false,
      .combat = { 0x1e4, 0x78e6c0, 0xe0, 0xe4, legacyWeapons,
                  0x553220, 0x553270, 0x5532c0, 0x553590, 0x15, 0x553820, 0x1a03c0 },
      .movement = { 0x1e8, 0x78e9e8, 0x70, 0x78, 0x488f60, 0x55b7e0 },
      .vitals = { 0x98, 0xb8, 0x1dea30, 0x1b8850, 0x92ad0, 0x87010, true },
      .inventory = { 0x1f4, 0x8c, 0x98, 4, 4, 12, 0, 0x1d8cf0, 0x1d8620, 0x1d9547 },
      .grantOps = { 0x486770, 0x1e49b0, 0x1e4910, 0x43c260 },
      .hero = { 0x1ec, 0xd4, 0xe4, 0xdc },
      .queue = { 0xa4, 0x92670, 0x45c840 },
      .ability = { 0x1d8, 0x935a0, 0x886f0, 0x439030, 0x439090, 0x439390 },
      .spell = { 0x46fc70, 183, 233 },
      .variant = { 0x18bec0, 0x19cd80, false, false, false },
      .abilityFactory = { 0x5cc280, 0x5cc2a1 },
      .appearance = { 0x1da790, 0x89530, 0x6e4e0, 0x2d0, 0x30, 0x94, 24, 34, true },
      .animation = { 0x377d0, 0x377f0, 0x4cca0, 0x2fc,
                     { 0xa4, 0x1a1350, 0x50fb0 }, { 0xec, 0x1a1b00, 0x50fd0 }, true },
      .attachment = { 0x4e500, 0x1ec4e0, 0x4de90, true },
      .changeType = 0x1a37c0,
      .selection = 0x34, .playerTechCount = 0x315ed0, .handles = { 0xcb, 0x327a10, 0xc1 },
      .agents = { ResolverApi::Manager, 0x327540, 0xc, 0, 0, 0x27, 0, 0x29b2e0, 0x8722bc },
      .assembly = {0x18d0c0, 0x18cb50, 0x11, 0x1f},
      .objects = {0x18ccbe, 0x3c2800, 0x3c2820, 0x3e1d50, 0x709298, {0x712dfc, 0x712d6c, 0x712dd8, 0x712d48} },
      .framePrefix = "\x55\x8b\xec\x81\xec\xfc\x00\x00\x00"sv,
      .lookupPrefix = "\x55\x8b\xec\x51\x53\x56\x8b\xf1\x57\xb9\x05\x00\x00\x00\x89\x75\xfc"sv,
      .internPrefix = "\x55\x8b\xec\x51\x53\x8b\x5d\x08\x56\x8b"sv,
      .namePrefix = "\x55\x8b\xec\x8b\x91\x90\x28\x00\x00\x8b"sv,
      .resolvePrefix = "\x55\x8b\xec\x53\x56\x57\x8b\xb9\x80\x28"sv,
      .vmCount = 0x8c,
      .jass = {.nativeName = 0x18, .pool = 0x2870,
               .arrayCount = 8, .symbols = ReverseSymbols{.table = 8, .count = 4, .nodes = 8, .key = 0x14, .value = 0x18}},
      .source = &source120,
      .view = SourceViewLayout{16, {0x30, 0x40, 0x34, 0x48},
          {0x875728, 0x87574c, 0x875734, 0x875754}, {0x875760, 0x87576c, 0, 0x875774},
          {0x3bd3d0, 0x3b61d0, 0x3b9030, 0x3bf520}, {0x3c9110, 0x3c9310, 0, 0x3c9880}, 0x3c0160, 0x3ce0c0},
      .definitions = DefinitionLayout{{0x870ac0, 0x86fd80, 0x870cc0}, 0x414d0, 0x18e3f0, 0x18fa20, 0x1a55d0, 0x18c6c0, 7, 3,
          {0x1950c0, 0x195960, 0x195a50, 0x1d7ff0, 0x870d14, ItemCall::Fastcall, 2}, 0x80f0, RuleAbi::FastcallInt},
      .publication = PublicationLayout{
          PublicationCall::Fastcall, PathAbi::Fastcall4,
          ProfilePools{{0x86e7a8, 0x86e524}},
          {0x111700, 0x1118d0}, 0x1bf5a0, 0x191f60, 0x192000, 0x1920e0, 0x192f50,
          0x1bf5b3, 0x1bf5d8, 0x1121a0, 0x190dd8},
    },
    // 1.24e
    {
      .image = EngineImage::GameDll,
      .identity = {0x4b88323b, 0xbd4000},
      .getInstance = 0x4c3fd0, .lookupNative = 0x44f510, .lookupCall = 0x44f518,
      .update = 0x39cbd0, .frameAnchor = GameBuild::ClockCall{0x39cc40, 0x4d3e30}, .reset = 0x455260,
      .graphics = {0x52fd70, 0x584, Callback::EndScene, Backend::D3D8, "\x8b\x81\x84\x05\x00\x00\x8b\x08\x8b\x91\x8c\x00\x00\x00"sv},
      .internCode = 0x45d960, .codeName = 0x45bdc0, .resolveCode = 0x45f3d0,
      .internCall = 0x45da00, .writeCodeCall = 0x45d6bf, .readCodeCall = 0x45ebf3,
      .vmCode = 0x2888, .vmSymbols = 0x2858, .internString = 0x45dd20, .stringSite = 0x44c1fb,
      .scriptReader = {0x4592e0, ScriptReaderAbi::NextSource, 0x30, 0xa0, 0xa4, 0x0090b983},
      .hasTables = true,
      .combat = { 0x1e8, 0x8c468c, 0xe0, 0xe4, legacyWeapons,
                  0xc77c0, 0xc7800, 0xc7840, 0xc9cc0, 0x13, 0xc7ae0, 0x2774e0 },
      .movement = { 0x1ec, 0x93c1b4, 0x70, 0x78, 0x781c0, 0x203b00 },
      .vitals = { 0x98, 0xb8, 0x2acf70, 0x279a70, 0x477ff0, 0x40770, true },
      .inventory = { 0x1f8, 0x8c, 0x98, 4, 4, 12, 0, 0x2b8780, 0x2b8380, 0x2ba1e6 },
      .grantOps = { 0x7a8f0, 0x2b3ff0, 0x2b3fc0, 0x2f800 },
      .hero = { 0x1f0, 0xd4, 0xe4, 0xdc },
      .queue = { 0xa4, 0x477eb0, 0x62f50 },
      .ability = { 0x1dc, 0x4791c0, 0x4733a0, 0x538a0, 0x53900, 0x21fb0 },
      .spell = { 0x38bb0, 183, 233 },
      .variant = { 0x2662b0, 0x2661e0, false, false, false },
      .abilityFactory = { 0x24d900, 0x24d919 },
      .appearance = { 0x2ba700, 0x474eb0, 0xcca0, 0x2d4, 0x30, 0x94, 24, 34, true },
      .animation = { 0x50ce50, 0x50ce70, 0x4d8700, 0x300,
                     { 0xa4, 0x282a40, 0x4e91c0 }, { 0xec, 0x26e8a0, 0x4e91e0 }, true },
      .attachment = { 0x4d7f80, 0x2ab760, 0x4d7e70, true },
      .changeType = 0x2a2a40,
      .selection = 0x34, .playerTechCount = 0x40be80, .handles = { 0x2e, 0x4317c0, 0x24 },
      .agents = { ResolverApi::Fastcall, 0x3c1650, 0xc, 0x12, 0x3cec30, 0x16, 0, 0x3a8ba0, 0xacd44c },
      .assembly = {0x256f70, 0x256cd0, 0x11, 0x1f},
      .objects = {0x256ea1, 0x70d0a0, 0x70d080, 0x728c80, 0x944d68, {0x93e69c, 0x93e6fc, 0x93e6cc, 0x93e75c} },
      .framePrefix = "\x6a\xff\x68"sv, .frameHandler = 0x835f6b,
      .lookupPrefix = "\x56\x8b\xf1\xb9\x05\x00\x00\x00"sv,
      .internPrefix = "\x56\x57\x8b\x7c\x24\x0c\x85\xff\x8b\xf1"sv,
      .namePrefix = "\x8b\x44\x24\x04\x8b\x89\x94\x28\x00\x00"sv,
      .resolvePrefix = "\x8b\x44\x24\x04\x8b\x89\x84\x28\x00\x00"sv,
      .vmCount = 0x8c,
      .jass = {.arrayCount = 8, .symbols = ReverseSymbols{.table = 8, .count = 4, .nodes = 8, .key = 0x14, .value = 0x18}},
      .source = &source124,
      .view = SourceViewLayout{16, {0x30, 0x40, 0x34, 0x48},
          {0xaf1f28, 0xaf1f4c, 0xaf1f34, 0xaf1f54}, {0xaf1f60, 0xaf1f6c, 0, 0xaf1f74},
          {0x710430, 0x710c30, 0x7102c0, 0x710530}, {0x70ed10, 0x70ede0, 0, 0x70f090}, 0x70c890, 0x6f52f0},
      .definitions = DefinitionLayout{{0xacb2b4, 0xacaca0, 0xacba24}, 0x4c9020, 0x257120, 0x264360, 0x2a7270, 0x2669e0, 7, 3,
          {0x257e80, 0x25d170, 0x253750, 0x2bb450, 0xacb9fc, ItemCall::EaxEsi, 2}, 0x9910, RuleAbi::FastcallInt},
      .publication = PublicationLayout{
          PublicationCall::Fastcall, PathAbi::Fastcall4,
          ProfilePools{{0xacc72c, 0xacc754}},
          {0x32d3c0, 0x32d420}, 0x27b470, 0x25c5f0, 0x263a20, 0x2534a0, 0x260e50,
          0x27b48f, 0x27b4b2, 0x32da60, 0x265594},
    },
    // 1.27a
    {
      .image = EngineImage::GameDll,
      .identity = {0x56bd0e1c, 0xcd8000},
      .getInstance = 0x04efb0, .lookupNative = 0x7e2fe0, .lookupCall = 0x7e2fe8,
      .update = 0x368480, .frameAnchor = GameBuild::ClockCall{0x3684f3, 0x186d60}, .reset = 0x7e2e40,
      .graphics = {0xecff0, 0x584, Callback::EndScene, Backend::D3D9, "\x8b\x81\x84\x05\x00\x00\x50\x8b\x08"sv},
      .internCode = 0x7ece50, .codeName = 0x7ecf00, .resolveCode = 0x7f2ed0,
      .internCall = 0x7ec551, .writeCodeCall = 0x7f0a62, .readCodeCall = 0x7eec53,
      .vmCode = 0x2888, .vmSymbols = 0x2858, .internString = 0x7f1540, .stringSite = 0x7e2d5b,
      .scriptReader = {0x7ebf00, ScriptReaderAbi::NextSource, 0x30, 0xa0, 0xa4, 0x0090b983},
      .hasTables = true,
      .combat = { 0x1e8, 0x9addbc, 0xe0, 0xe4, legacyWeapons,
                  0x478a70, 0x478b10, 0x478a30, 0x4787c0, 0x14, 0x47af40, 0x652c40 },
      .movement = { 0x1ec, 0xa34fd8, 0x70, 0x78, 0x471cd0, 0x5de0a0 },
      .vitals = { 0x98, 0xb8, 0x633000, 0x652fa0, 0x3af40, 0x37350, true },
      .inventory = { 0x1f8, 0x8c, 0x98, 4, 4, 12, 0, 0x63b4e0, 0x63c0f0, 0x6388f9 },
      .grantOps = { 0x471160, 0x6ad4e0, 0x6aa8e0, 0x3f74d0 },
      .hero = { 0x1f0, 0xd4, 0xe4, 0xdc },
      .queue = { 0xa4, 0x3adf0, 0x3dd7e0 },
      .ability = { 0x1dc, 0x44150, 0x38ae0, 0x3e9fa0, 0x3ee3c0, 0x3e4860 },
      .spell = { 0x3f72b0, 183, 233 },
      .variant = { 0x689d70, 0x695180, false, false, false },
      .abilityFactory = { 0x454eb0, 0x454ed0 },
      .appearance = { 0x63dd90, 0x3b720, 0x76dec0, 0x2d4, 0x30, 0x94, 24, 34, true },
      .animation = { 0x12f610, 0x12f630, 0x186820, 0x300,
                     { 0xa4, 0x67f540, 0x18ecb0 }, { 0xec, 0x67f510, 0x18eb80 }, true },
      .attachment = { 0x185ca0, 0x6ba4a0, 0x184d50, true },
      .changeType = 0x653220,
      .selection = 0x34, .playerTechCount = 0x2486d0, .handles = { 0x30, 0x2651d0, 0x26 },
      .agents = { ResolverApi::Fastcall, 0x1cead0, 0xc, 0xf, 0x1d23b0, 0x15, 0, 0x1c3200, 0xbe4238 },
      .assembly = {0x6958a0, 0x6955f0, 0x11, 0x1f},
      .objects = {0x6957e0, 0x6d7e50, 0x6e8520, 0x702d60, 0x95211c, {0xa4ddec, 0xa4de44, 0xa4de14, 0xa4de9c} },
      .framePrefix = "\x55\x8b\xec\x6a\xff\x68"sv, .frameHandler = 0x8db7a8,
      .lookupPrefix = "\x56\x8b\xf1\xb9\x05\x00\x00\x00"sv,
      .internPrefix = "\x55\x8b\xec\x56\x8b\x75\x08\x57\x8b\xf9"sv,
      .namePrefix = "\x55\x8b\xec\x56\x8b\xb1\x94\x28\x00\x00"sv,
      .resolvePrefix = "\x55\x8b\xec\xff\x75\x08\x8b\x89\x84\x28"sv,
      .vmCount = 0x8c,
      .jass = {.arrayCount = 8, .symbols = ReverseSymbols{.table = 8, .count = 4, .nodes = 8, .key = 0x14, .value = 0x18}},
      .source = &source127,
      .view = SourceViewLayout{16, {0x30, 0x40, 0x34, 0x48},
          {0xbed470, 0xbed494, 0xbed47c, 0xbed49c}, {0xbed4a8, 0xbed4b4, 0, 0xbed4bc},
          {0x6c0380, 0x6bf400, 0x6bfae0, 0x6c04e0}, {0x6c0460, 0x6bf480, 0, 0x6c05f0}, 0x6bf790, 0x6e4420},
      .definitions = DefinitionLayout{{0xbec470, 0xbecd28, 0xbec238}, 0x17a710, 0x682b00, 0x693130, 0x64e810, 0x68edf0, 7, 3,
          {0x682610, 0x690550, 0x68b4a0, 0x638e20, 0xbec260, ItemCall::Fastcall, 2}, 0x29b80, RuleAbi::FastcallInt},
      .publication = PublicationLayout{
          PublicationCall::Fastcall, PathAbi::Fastcall4,
          ProfilePools{{0xbe6114, 0xbe613c}},
          {0x327020, 0x322c30}, 0x66ba00, 0x691040, 0x690f00, 0x68b500, 0x6983f0,
          0x66ba23, 0x66ba51, 0x335730, 0x6944ac},
    },
    // 1.29.2.9231 EXE, caller-clean globals and native reverse code names.
    {
      .image = EngineImage::Main,
      .identity = {0x5ae8f617, 0xebb000},
      .getInstance = 0x5df90, .lookupNative = 0x4cc290, .lookupCall = 0x4cc295,
      .update = 0x2118e0, .frameAnchor = GameBuild::ClockCall{0x211968, 0x40e3d0}, .reset = 0x4cc030,
      .graphics = {0x3dc400, 0x59c, Callback::EndScene, Backend::D3D9, "\x55\x8b\xec\x83\xec\x28\xa1"sv},
      .internCode = 0x4d3500, .codeName = 0x4d35d0, .resolveCode = 0x4d8a70,
      .internCall = 0x4d2ec1, .writeCodeCall = 0x4d3fae, .readCodeCall = 0x4d4f3d,
      .vmCode = 0x2888, .vmSymbols = 0x2858, .internString = 0x4d7230, .stringSite = 0x4cbe7e,
      .scriptReader = {0x4e09a0, ScriptReaderAbi::NextBuffer, 0x28, 0x1c, 8, 0x83ec8b55},
      .hasTables = true,
      .combat = { 0x3f4, 0xb1762c, 0x1e8, 0x1ec, modernWeapons,
                  0x71e770, 0x71e810, 0x71e730, 0x71e490, 0x14, 0x720690, 0x280070 },
      .movement = { 0x3f8, 0xb24fc8, 0x74, 0x7c, 0x2d91f0, 0x767720 },
      .vitals = { 0x1a0, 0x1c0, 0x2be8c0, 0x280350, 0x400f40, 0x707f0, false },
      .inventory = { 0x404, 0x194, 0x1a0, 4, 4, 12, 0, 0x2c2620, 0x2c2170, 0x2c38fb },
      .grantOps = { 0x2d8530, 0x2e0d20, 0x2dd220, 0x6eed0 },
      .hero = { 0x3fc, 0xd8, 0xe8, 0xe0 },
      .queue = { 0xa8, 0x400d80, 0x7577a0 },
      .ability = { 0x3e8, 0x3fc7e0, 0x3f2610, 0x6e0c0, 0x6e630, 0x6e070 },
      .spell = { 0x74a230, 183, 235 },
      .variant = { 0x2ace00, 0x2b6c50, true, false, true },
      .abilityFactory = { 0x6f3ba0, 0x6f3bbb },
      .appearance = { 0x2c2930, 0x3fcc50, 0x303d40, 0x4e0, 0x34, 0x94, 22, 34, false },
      .animation = { 0x51c870, 0x51c8a0, 0x566f20, 0x50c,
                     { 0x9c, 0x2a08b0, 0x56cc50 }, { 0xe4, 0x2a0880, 0x56caa0 }, false },
      .attachment = { 0x566190, 0x2bbc30, 0x564d70, false },
      .changeType = 0x2805e0,
      .selection = 0x34, .playerTechCount = 0xbd4a0, .handles = { 0x46, 0xe72c0, 0x29 },
      .agents = { ResolverApi::Stack, 0x80fb0, 0xc, 0, 0, 0x18, 0, 0x77710, 0xd3b6f4 },
      .assembly = {0x2b7310, 0x2b7060, 0x27, 0x35},
      .objects = {0x2b7250, 0x32eb80, 0x331af0, 0x30e320, 0xa6c818, {0xaa0450, 0xaa04a8, 0xaa0478, 0xaa0500}, ReaderAbi::Stack,
                  StormArchive{0x39740, 0x37ef0, 0x28980, 0x28e48, 0x2898a,
                               {0x28fe7, 0x28a17}, 0x32eb99, 0x30e438}},
      .framePrefix = "\x53\x8b\xdc\x83\xec\x08\x83\xe4\xf8"sv,
      .lookupPrefix = "\x55\x8b\xec\x6a\x05"sv,
      .internPrefix = "\x55\x8b\xec\x53\x8b\xd9"sv,
      .namePrefix = "\x55\x8b\xec\x8b\x91\x94\x28\x00\x00"sv,
      .resolvePrefix = "\x55\x8b\xec\xff\x75\x08\x8b\x89\x84\x28\x00\x00"sv,
      .reverseInsert = 0x4d42c0, .assignName = 0x68d70,
      .vmCount = 0x90, .stackGlobals = true,
      .jass = {.nativeName = 0x18, .pool = 0x2874, .poolCount = 0,
               .symbols = IndexedSymbols{.table = 8, .count = 0, .nodes = 4, .key = 0x14}},
      .source = &source129,
      .view = SourceViewLayout{12, {0x30, 0x40, 0x34, 0x48},
          {0xd3ffcc, 0xd3fff0, 0xd3ffd8, 0xd3fff8}, {0xd40004, 0xd40010, 0, 0xd40018},
          {0x366ba0, 0x36f700, 0x369d20, 0x370d30}, {0x323bf0, 0x323960, 0, 0x323d00}, 0x32aed0, 0x323780},
      .definitions = DefinitionLayout{{0xd3e8d8, 0xd3f048, 0xd3f270}, 0x55c860, 0x2a71e0, 0x2b3bf0, 0x27c4c0, 0x2aefb0, 6, 3,
          {0x2a6ce0, 0x2b0ee0, 0x2ade90, 0x2c3db0, 0xd3f2a0, ItemCall::Cdecl, 2}, 0x2fa10, RuleAbi::CdeclInt},
      .publication = PublicationLayout{
          PublicationCall::Cdecl, PathAbi::Cdecl4,
          ProfilePools{{0xd3d410, 0xd3d2a8}},
          {0x1c76b0, 0x1bfc80}, 0x295070, 0x2b19a0, 0x2b1780, 0x2adef0, 0x2b8f10,
          0x295096, 0x2950c1, 0x1d26e0, 0x2b612c},
      .verifyExtra = verify129,
    },
    // JASS maps only. No in-world Publication.
    {
      .image = EngineImage::Main,
      .identity = {0x5cf8737a, 0x1f95000},
      .getInstance = 0x2bf7d0, .lookupNative = 0x114fa30, .lookupCall = 0x114fa35,
      .update = 0xb248c0, .frameAnchor = GameBuild::ClockCall{0xb2494b, 0xd7a470}, .reset = 0x114f420,
      .graphics = {0xd43630, 0x4f4, Callback::Submit, Backend::D3D9, "\x55\x8b\xec\x51\x56\xff\x75\x08\x8b\xf1"sv},
      .internCode = 0x1157e20, .codeName = 0x1157f20, .resolveCode = 0x115e020,
      .internCall = 0x1157771, .writeCodeCall = 0x115b3ce, .readCodeCall = 0x1159ad2,
      .vmCode = 0x2894, .vmSymbols = 0x285c, .internString = 0x115bf70, .stringSite = 0x114f27b,
      .scriptReader = {0x11669f0, ScriptReaderAbi::NextBuffer, 0x28, 0x1c, 8, 0x83ec8b55},
      .hasTables = true,
      .combat = { 0x460, 0x175b278, 0x1f8, 0x1fc, modernWeapons,
                  0x3c9990, 0x3c9a30, 0x3c9950, 0x3c96b0, 0x14, 0x3cb220, 0xc02260 },
      .movement = { 0x454, 0x175ade0, 0x74, 0x7c, 0xbb2360, 0x3bc970 },
      .vitals = { 0x1a4, 0x1cc, 0xbd5330, 0xc03500, 0xd68630, 0x2fb0d0, false },
      .inventory = { 0x44c, 0x5d8, 0x1e4, 50, 4, 20, 16, 0, 0, 0, 0xbb8d60 },
      .grantOps = { 0xbb15f0, 0xbbe610, 0xbbb970, 0x2f95c0 },
      .hero = { 0x450, 0xd8, 0xe8, 0xe0 },
      .queue = { 0xa8, 0xd68490, 0x302600 },
      .ability = { 0x408, 0xd6b5a0, 0xd69150, 0x2f7c30, 0x2f82f0, 0x2f7be0, ActivationAbi::ExtraFlag },
      .spell = { 0x3a1d80, 184, 275 },
      .variant = { 0x2f0be0, 0x2f1e80, true, true, true },
      .abilityFactory = { 0x4612b0, 0x4612fa },
      .appearance = { 0xbb41a0, 0xd6b990, 0xc722e0, 0x568, 0x34, 0x80, 22, 32, false },
      .animation = { 0xea01f0, 0xea0220, 0xf074e0, 0x58c,
                     { 0x9c, 0xbabb30, 0xf0d160 }, { 0xe4, 0xbabb00, 0xf0cf20 }, false },
      .attachment = { 0xf06620, 0xbd2280, 0xf051f0, false },
      .changeType = 0xba73b0,
      .selection = 0x48, .playerTechCount = 0x6c6090, .handles = { 0x23, 0x8eee90 },
      .agents = { ResolverApi::Stack, 0x6fdb80, 0xc, 0, 0x7055f0, 0x15f, 0x14b },
      .assembly = {0xbe1f60, 0xbe1db0, 0x27, 0x35},
      .objects = {0xbe1ed3, 0xcb6a00, 0xcb9ca0, 0xc8ccc0, 0x172f55c, {0x1830d30, 0x1830d88, 0x1830d58, 0x1830de0}, ReaderAbi::StackBool,
                  CascFiles{0x2d77d0, 0x2d7db0, 0x28c130,
                            0xc8cdb0, 0xc8ce52, 0x2d7e09, 0xc8ce8b}},
      .framePrefix = "\x53\x8b\xdc\x83\xec\x08\x83\xe4\xf8"sv,
      .lookupPrefix = "\x55\x8b\xec\x6a\x05"sv,
      .internPrefix = "\x55\x8b\xec\x51\x53\x57\x8b\xf9\x8b\x9f\x98\x28"sv,
      .namePrefix = "\x55\x8b\xec\x8b\x45\x08\x8d\x55\x08\x8b\x89\xa0\x28"sv,
      .resolvePrefix = "\x55\x8b\xec\xff\x75\x08\x8b\x89\x90\x28\x00\x00"sv,
      .reverseInsert = 0x1158af0, .assignName = 0x2c08a0,
      .vmCount = 0x90, .stackGlobals = true,
      .jass = {.nativeName = 0x14, .pool = 0x2880, .poolCount = 0, .byteBoolean = true, .scriptInstance = 0x2860, .scriptVtable = 0x1858970, .reverseKey = 0x14,
               .symbols = IndexedSymbols{.table = 8, .count = 0, .nodes = 4, .key = 0x14}},
      .source = &source131,
      .view = SourceViewLayout{20, {0x118, 0x19c, 0x11c, 0x1a0},
          {0x1b2ef78, 0x1b2ef9c, 0x1b2ef84, 0x1b2efa4}, {0x1b2efb0, 0x1b2efbc, 0, 0x1b2efc4},
          {0xd02a10, 0xcf83d0, 0xcfc6f0, 0xd05080}, {0xc95e80, 0xc95a70, 0, 0xc96010}, 0xcb2960, 0xcb28f0},
      .definitions = DefinitionLayout{{0x1ab21f8, 0x1aaf8d4, 0x1ab1fe0}, 0xefc930, 0xc61830, 0xc66b40, 0xbc39b0, 0x2f1a00, 6, 0,
          {0xc6d870, 0xc6e740, 0xc6e2b0, 0xbb58e0, 0x1b2d3c4, ItemCall::Cdecl, 3}, 0x2882b0, RuleAbi::CdeclBool},
      .publication = PublicationLayout{
          PublicationCall::Cdecl, PathAbi::Cdecl5,
          InlineProfiles{{0x1ab17a0, 0x1ab17b0}, {0xac3900, 0xac2cd0}, 0xac5640},
          {0xad5490, 0xacc050}, 0xbcea30, 0xc66780, 0xc665f0, 0xc65e10, 0xc6a1b0,
          0xbcea58, 0xbcea81, 0xad7ff0, 0xc695ba},
      .startup = Startup::MessageLoop, .verifyExtra = verify131,
    },
#endif
  };

  // A new editable family must not silently inherit null native routes.
  static_assert([] {
    for (const auto& build : builds) {
      if (const auto* clock = std::get_if<GameBuild::ClockCall>(&build.frameAnchor)) {
        if (!clock->site || !clock->setter) return false;
      } else if (!std::get<GameBuild::FrameSlot>(build.frameAnchor).rva) return false;
      for (bool present : {bool(build.combat.attack), bool(build.movement.component),
                           bool(build.vitals.life), bool(build.inventory.capacity), bool(build.hero.component),
                           bool(build.queue.cancel), bool(build.spell.remaining), bool(build.changeType),
                           bool(build.appearance.itemRefresh), bool(build.animation.play),
                           bool(build.attachment.create), bool(build.playerTechCount)}) {
        if (present != build.hasInstances()) return false;
      }
      if (build.inventory.capacity > InventoryLayout::maxGrantCount) return false;
      if (!build.objects.load) {
        // The script compiler currently attaches through the map loader.
        if (build.scriptReader.entry || build.source || build.view || build.definitions || build.publication)
          return false;
        continue;
      }
      if (build.definitions) {
        if (!build.definitions->acceptsVersion) return false;
        const auto& item = build.definitions->item;
        if (!item.init || !item.row || !item.drop || !item.build || !item.count || !item.bindSlot)
          return false;
      }
      for (const auto& spec : objects::families) {
        const auto k = spec.kind;
        if (!build.objects.files[k] || !build.assembly.entry || !build.assembly.layer) return false;
        for (const auto& other : objects::families)
          if (other.kind != k && build.assembly.category[k] == build.assembly.category[other.kind])
            return false;
        auto m = metadataKind(k);
        if (const auto& v = build.view; v && (!v->owner[k] || !v->readers[k] || !v->metadata[m] ||
                                              !v->readerCtor[k] || !v->metadataCtor[m]))
          return false;
        if (build.definitions && bool(build.definitions->tables[k]) != hasGlobalDefinition(k))
          return false;
      }
    }
    return true;
  }());
}
