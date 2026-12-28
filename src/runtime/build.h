#pragma once

#include <cstdint>

namespace runtime {

struct ImageIdentity {
  const wchar_t* module;
  std::uint32_t timestamp;
  std::uint32_t imageSize;
};

struct StartupAbi {
  std::uint32_t checkpointRva;
  std::uint32_t readyContinuationRva;
  std::uint64_t readyFrameOffset;
  std::uint32_t flagClearMask;
  std::uint32_t acceptedFlags;
};

struct RuntimeBuild {
  ImageIdentity host;
  ImageIdentity loader;
  StartupAbi startup;
};

}  // namespace runtime
