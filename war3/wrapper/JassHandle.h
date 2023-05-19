#pragma once

struct JassHandle
{
  HObject handle;
  JassHandle(HObject const &handle) : handle(handle) {  }

  operator bool();
  bool operator==(JassHandle const &other) const;
};

