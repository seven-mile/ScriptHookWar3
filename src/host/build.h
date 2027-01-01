#pragma once

#include "client_image.h"

namespace host {

struct LoaderImage {
  const wchar_t* module;
  client::ImageId identity;
};

struct StartupQueueAbi {
  std::uint32_t anchors[3];
  std::uint32_t recordCount;
  std::uint32_t recordSize;
  std::uint32_t queueBeginOffset;
  std::uint32_t queueEndOffset;
  std::uint32_t queueCapacityOffset;
};

struct HostBuild {
  client::ImageId host;
  LoaderImage loader;
  StartupQueueAbi startup;
};

}  // namespace host
