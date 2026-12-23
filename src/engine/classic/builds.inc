// Exact client descriptors and additional per-image validation.
#ifndef _M_X64
  constexpr SourceBindings source120{
      SourceApi::Fastcall, 0x416c0, 0x42d00, 0x707a54, 0x44fb0, 0xaf0a, 0x45210,
      0x46500, 0x465c0, 0x46460, 0x46170, 0x70d4f8,
      {0x1ab045, 0x5480, 0x114323, 0x1144fa, 0x11437b, 0x114494, 0x1144f3, 0x114401, 0x46412, 0x10e812}, 0x10e832, 46};
  constexpr SourceBindings source124{
      SourceApi::Fastcall, 0x4cc290, 0x4ca830, 0x966b60, 0x4d23d0, 0x4c4ba0, 0x4d31c0,
      0x4d2c50, 0x4d1070, 0x4d2be0, 0x4d2bc0, 0x949838,
      {0x2a8775, 0x5d50, 0x30c1f3, 0x30c3c1, 0x30c219, 0x30c354, 0x30c3ba, 0x30c2ab, 0x30cc5a, 0x310bf2}, 0x310c12, 46};
  constexpr SourceBindings source127{
      SourceApi::Fastcall, 0x17c020, 0x17bc30, 0x964548, 0x18ae80, 0x4f1a0, 0x18b1d0,
      0x18af20, 0x18af60, 0x18afa0, 0x1897b0, 0x9884b0,
      {0x66b8ca, 0x25ca0, 0x329ca3, 0x335dd9, 0x31f0bb, 0x335d74, 0x335dd2, 0x335cd5, 0x18afc0, 0x3336d2}, 0x3336f1, 46};
  namespace v129 = classic::abi::exe129;
  constexpr SourceBindings source129{
      SourceApi::Cdecl, v129::slkOpen, v129::slkClose, v129::slkVtable,
      v129::txtCreate, v129::txtRelease, v129::txtLoad, v129::txtKeys,
      v129::txtSections, v129::txtCount, v129::txtValue, v129::profilePaths,
      {0x294f1a, 0x1cd00c, 0x1cfeb0, 0x1d000b, 0x1cfefb, 0x308046, 0x1d0005, 0x1c38cd, 0x14b464, 0x1cfee2}, 0x1cff08, v129::profileCount};
#endif
  namespace v131 = classic::abi::exe131;
  constexpr SourceBindings source131{
      SourceApi::SharedDb, v131::slkOpen, v131::slkClose, v131::slkVtable,
      v131::txtCreate, v131::moveDb, v131::txtLoad, v131::txtKeys,
      v131::txtSections, v131::txtCount, v131::txtValue, v131::profilePaths,
#ifdef _M_X64
      {0xd2a915, 0x2c196c, 0xcba14c, 0xcba159, 0xcb9016, 0xcba4c9, 0xcba5f7, 0xcb9b3b, 0xcb9d5c, 0xc0b5d5}, 0xc0b5da, v131::profileCount, 0, 0xcb8ff6};
#else
      {0xbc6319, 0x277713, 0xb648dd, 0xb64c60, 0xb63c3a, 0xb64b60, 0xb64c3f, 0xb6498c, 0xb645c9, 0xacbc36}, 0xacbc58, v131::profileCount, v131::copyDb, 0xb64c3a};
#endif
  // Supplemental evidence belongs to the exact image, independent of startup.
#ifdef _M_X64
  bool verify131(size_t base, const GameBuild& b) {
    const Probe p{base, b};
    return p.calls(0x1379446, 0x315090) && p.calls(0x1028060, b.reset) &&
           p.calls(0x10289f7, b.reset) && p.calls(0x13791b4, b.getInstance) &&
           p.matches(0x1028b60, "\x8b\x49\x08\xe9"sv) &&
           MemReadOffsetPtr<size_t>(base + 0x1028b64) == base + 0x13791a0 &&
           MemRead(base + 0x1c03a08 + 12 * sizeof(size_t)) == base + b.update;
  }
#else
  bool verify129(size_t base, const GameBuild& b) {
    const Probe p{base, b};
    return p.calls(0x4d2cc4, b.reverseInsert) && p.calls(0x4d2ccf, b.assignName);
  }
  bool verify131(size_t base, const GameBuild& b) {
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
  constexpr GameBuild builds[] = {
#ifdef _M_X64
    {
      .image = EngineImage::Main,
      .timestamp = 0x5cf873d1, .imageSize = 0x2647000,
      .getInstance = 0x314c60, .lookupNative = 0x1379c10, .lookupCall = 0x1379c1e,
      .update = 0xc73490, .clockCall = 0xc73526, .clockSetter = 0x10e5d30, .reset = 0x1379420,
      .internCode = 0x13843a0, .codeName = 0x1384500, .resolveCode = 0x138c4e0,
      .internCall = 0x1387040, .writeCodeCall = 0x1388482, .readCodeCall = 0x13867e1,
      .vmCode = 0x4908, .vmSymbols = 0x4898, .internString = 0x1389340, .stringSite = 0x13791fc,
      .hasTables = true,
      .units = {},
      .selection = { PlayerApi::Stack, 0x1b, 0x7b9880, 0x90, 0x27, 0xa03b70 },
      .objects = {0xd4a40f, 0xe406d0, 0x1c1caa8, 0xe444a0, 0xe0b8c0, 0x19d85d0, 0x1c1cb50, ReaderAbi::StackBool,
                  CascFiles{v131::fileExists, v131::fileRead, v131::fileAlloc,
                            0xe0ba3c, 0xe0bad7, 0x3323a7, 0xe0bb06}},
      .framePrefix = "\x48\x8b\xc4\x55\x56\x57\x41\x56\x41\x57"sv,
      .lookupPrefix = "\x40\x53\x48\x83\xec\x20\x48\x8b\xd9\xb9\x05"sv,
      .internPrefix = "\x48\x89\x74\x24\x18\x57\x48\x83\xec\x20"sv,
      .namePrefix = "\x4c\x8b\x89\x20\x49\x00\x00"sv,
      .resolvePrefix = "\x48\x83\xec\x28\x48\x8b\x89\x00\x49\x00\x00"sv,
      .vmCount = 0x110, .stackGlobals = true,
      .jass = {.nativeName = 0x28, .pool = 0x48e0, .poolCount = 0, .byteBoolean = true, .scriptInstance = 0x48a0, .scriptVtable = 0x1c62748,
               .symbols = IndexedSymbols{.table = 0x10, .count = 0, .nodes = 8, .key = 0x28}},
      .weapon = WeaponAccess::Blz, .weaponIndex = 0,
      .source = &source131, .startup = Startup::MessageLoop, .verifyExtra = verify131,
    },
#else
    // 1.20e uses the Game.dll import thunk for War3.exe ordinal 497.
    {
      .image = EngineImage::GameDll,
      .timestamp = 0x448e538c, .imageSize = 0x924000,
      .getInstance = 0xae5c, .lookupNative = 0x69e010, .lookupCall = 0x69e021,
      .update = 0x179bf0, .clockCall = 0x179c2d, .clockSetter = 0x4dd90, .reset = 0x69e820,
      .internCode = 0x6ae2d0, .codeName = 0x6ae5e0, .resolveCode = 0x6b2fd0,
      .internCall = 0x6ae5b2, .writeCodeCall = 0x6aeacf, .readCodeCall = 0x6af29e,
      .vmCode = 0x2884, .vmSymbols = 0x2854, .internString = 0x6adc80, .stringSite = 0x69f13b,
      .hasTables = false,
      .units = { 0x2c00a0, 0x27, 0x327540, 0x1e4, 0x78e6c0, 0x8722bc, 0x29b2e0 },
      .selection = { PlayerApi::Manager, 0xce, 0x327540, 0x34, 0xcb, 0x327a10, 0xc1, 0x29b2e0, 0x8722bc },
      .objects = { 0x18ccbe, 0x3c2800, 0x712dfc, 0x3c2820, 0x3e1d50, 0x709298, 0x712d6c },
      .framePrefix = "\x55\x8b\xec\x81\xec\xfc\x00\x00\x00"sv,
      .lookupPrefix = "\x55\x8b\xec\x51\x53\x56\x8b\xf1\x57\xb9\x05\x00\x00\x00\x89\x75\xfc"sv,
      .internPrefix = "\x55\x8b\xec\x51\x53\x8b\x5d\x08\x56\x8b"sv,
      .namePrefix = "\x55\x8b\xec\x8b\x91\x90\x28\x00\x00\x8b"sv,
      .resolvePrefix = "\x55\x8b\xec\x53\x56\x57\x8b\xb9\x80\x28"sv,
      .vmCount = 0x8c,
      .jass = {.nativeName = 0x18, .pool = 0x2870,
               .symbols = ReverseSymbols{.table = 8, .count = 4, .nodes = 8, .key = 0x14, .value = 0x18}},
      .weapon = WeaponAccess::Component, .weaponIndex = 0,
      .source = &source120,
    },
    // 1.24e
    {
      .image = EngineImage::GameDll,
      .timestamp = 0x4b88323b, .imageSize = 0xbd4000,
      .getInstance = 0x4c3fd0, .lookupNative = 0x44f510, .lookupCall = 0x44f518,
      .update = 0x39cbd0, .clockCall = 0x39cc40, .clockSetter = 0x4d3e30, .reset = 0x455260,
      .internCode = 0x45d960, .codeName = 0x45bdc0, .resolveCode = 0x45f3d0,
      .internCall = 0x45da00, .writeCodeCall = 0x45d6bf, .readCodeCall = 0x45ebf3,
      .vmCode = 0x2888, .vmSymbols = 0x2858, .internString = 0x45dd20, .stringSite = 0x44c1fb,
      .hasTables = true,
      .units = { 0x3c6450, 4, 0x3be7f0, 0x1e8, 0x8c468c },
      .selection = { PlayerApi::Fastcall, 0x18, 0x3be010, 0x34, 0x2e, 0x4317c0, 0x24, 0x3a8ba0, 0xacd44c },
      .objects = { 0x256ea1, 0x70d0a0, 0x93e69c, 0x70d080, 0x728c80, 0x944d68, 0x93e6fc },
      .framePrefix = "\x6a\xff\x68"sv, .frameHandler = 0x835f6b,
      .lookupPrefix = "\x56\x8b\xf1\xb9\x05\x00\x00\x00"sv,
      .internPrefix = "\x56\x57\x8b\x7c\x24\x0c\x85\xff\x8b\xf1"sv,
      .namePrefix = "\x8b\x44\x24\x04\x8b\x89\x94\x28\x00\x00"sv,
      .resolvePrefix = "\x8b\x44\x24\x04\x8b\x89\x84\x28\x00\x00"sv,
      .vmCount = 0x8c,
      .jass = {.symbols = ReverseSymbols{.table = 8, .count = 4, .nodes = 8, .key = 0x14, .value = 0x18}},
      .weapon = WeaponAccess::Component, .weaponIndex = 0,
      .source = &source124,
    },
    // 1.27a
    {
      .image = EngineImage::GameDll,
      .timestamp = 0x56bd0e1c, .imageSize = 0xcd8000,
      .getInstance = 0x04efb0, .lookupNative = 0x7e2fe0, .lookupCall = 0x7e2fe8,
      .update = 0x368480, .clockCall = 0x3684f3, .clockSetter = 0x186d60, .reset = 0x7e2e40,
      .internCode = 0x7ece50, .codeName = 0x7ecf00, .resolveCode = 0x7f2ed0,
      .internCall = 0x7ec551, .writeCodeCall = 0x7f0a62, .readCodeCall = 0x7eec53,
      .vmCode = 0x2888, .vmSymbols = 0x2858, .internString = 0x7f1540, .stringSite = 0x7e2d5b,
      .hasTables = true,
      .units = { 0x1e6670, 6, 0x1d1550, 0x1e8, 0x9addbc },
      .selection = { PlayerApi::Fastcall, 0x1a, 0x1d03d0, 0x34, 0x30, 0x2651d0, 0x26, 0x1c3200, 0xbe4238 },
      .objects = { 0x6957e0, 0x6d7e50, 0xa4ddec, 0x6e8520, 0x702d60, 0x95211c, 0xa4de44 },
      .framePrefix = "\x55\x8b\xec\x6a\xff\x68"sv, .frameHandler = 0x8db7a8,
      .lookupPrefix = "\x56\x8b\xf1\xb9\x05\x00\x00\x00"sv,
      .internPrefix = "\x55\x8b\xec\x56\x8b\x75\x08\x57\x8b\xf9"sv,
      .namePrefix = "\x55\x8b\xec\x56\x8b\xb1\x94\x28\x00\x00"sv,
      .resolvePrefix = "\x55\x8b\xec\xff\x75\x08\x8b\x89\x84\x28"sv,
      .vmCount = 0x8c,
      .jass = {.symbols = ReverseSymbols{.table = 8, .count = 4, .nodes = 8, .key = 0x14, .value = 0x18}},
      .weapon = WeaponAccess::Component, .weaponIndex = 0,
      .source = &source127,
    },
    // 1.29.2.9231 EXE, caller-clean globals and native reverse code names.
    {
      .image = EngineImage::Main,
      .timestamp = 0x5ae8f617, .imageSize = 0xebb000,
      .getInstance = 0x5df90, .lookupNative = 0x4cc290, .lookupCall = 0x4cc295,
      .update = 0x2118e0, .clockCall = 0x211968, .clockSetter = 0x40e3d0, .reset = 0x4cc030,
      .internCode = 0x4d3500, .codeName = 0x4d35d0, .resolveCode = 0x4d8a70,
      .internCall = 0x4d2ec1, .writeCodeCall = 0x4d3fae, .readCodeCall = 0x4d4f3d,
      .vmCode = 0x2888, .vmSymbols = 0x2858, .internString = 0x4d7230, .stringSite = 0x4cbe7e,
      .hasTables = true,
      .units = {},
      .selection = { PlayerApi::Stack, 0x1d, 0x82770, 0x34, 0x46, 0xe72c0, 0x29, 0x77710, 0xd3b6f4 },
      .objects = {0x2b7250, 0x32eb80, 0xaa0450, 0x331af0, 0x30e320, 0xa6c818, 0xaa04a8, ReaderAbi::Stack,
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
      .weapon = WeaponAccess::Blz, .weaponIndex = 1,
      .source = &source129, .verifyExtra = verify129,
    },
    // JASS maps only. No in-world Publication.
    {
      .image = EngineImage::Main,
      .timestamp = 0x5cf8737a, .imageSize = 0x1f95000,
      .getInstance = 0x2bf7d0, .lookupNative = 0x114fa30, .lookupCall = 0x114fa35,
      .update = 0xb248c0, .clockCall = 0xb2494b, .clockSetter = 0xd7a470, .reset = 0x114f420,
      .internCode = 0x1157e20, .codeName = 0x1157f20, .resolveCode = 0x115e020,
      .internCall = 0x1157771, .writeCodeCall = 0x115b3ce, .readCodeCall = 0x1159ad2,
      .vmCode = 0x2894, .vmSymbols = 0x285c, .internString = 0x115bf70, .stringSite = 0x114f27b,
      .hasTables = true,
      .units = {},
      .selection = { PlayerApi::Stack, 0x19, 0x700380, 0x48, 0x23, 0x8eee90 },
      .objects = {0xbe1ed3, 0xcb6a00, 0x1830d30, 0xcb9ca0, 0xc8ccc0, 0x172f55c, 0x1830d88, ReaderAbi::StackBool,
                  CascFiles{v131::fileExists, v131::fileRead, v131::fileAlloc,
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
      .weapon = WeaponAccess::Blz, .weaponIndex = 0,
      .source = &source131, .startup = Startup::MessageLoop, .verifyExtra = verify131,
    },
#endif
  };
