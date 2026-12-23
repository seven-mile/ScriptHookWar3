#pragma once
#include "pch.h"

DECLARE_HANDLE(HObject);
typedef HObject
  HPlayer, HUnit, HItem, HWidget, HString, HGroup, HCode,
  HTrigger, HTriggerAction, HEvent, HDialog, HAbility,
  HDialogButton, HLocation, HFogModifier, HRect;
static_assert(sizeof(HObject) == sizeof(void*));
