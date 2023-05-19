#include "../../pch.h"
#include "JassHandle.h"

JassHandle::operator bool()
{
  return handle;
}

bool JassHandle::operator==(JassHandle const &other) const
{
  return handle == other.handle;
}
