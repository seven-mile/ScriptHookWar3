#pragma once

#include <cstdint>

namespace runtime {

struct ImageIdentity {
  const wchar_t* module;
  std::uint32_t timestamp;
  std::uint32_t imageSize;
};

struct StartupQueueAbi {
  std::uint32_t anchors[3];
  std::uint32_t recordCount;
  std::uint32_t recordSize;
  std::uint32_t queueBeginOffset;
  std::uint32_t queueEndOffset;
  std::uint32_t queueCapacityOffset;
};

struct RuntimeBuild {
  ImageIdentity host;
  ImageIdentity loader;
  StartupQueueAbi startup;
};

}  // namespace runtime
