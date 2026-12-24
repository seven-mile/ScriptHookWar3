#pragma once
#include <string_view>

namespace objects {
  // WE type names describe editor widgets. Only assign a codec when the
  // corresponding W3U/W3A/W3T payload representation is known.
  struct FieldType {
    const char* wire = nullptr;
    const char* target = nullptr;
    bool list = false;
  };
  inline FieldType describe(std::string_view type) {
    if (type == "int" || type == "bool")
      return {"int"};
    if (type == "real")
      return {"real"};
    if (type == "unreal")
      return {"unreal"};
    if (type == "unitCode")
      return {"string", "units"};
    if (type == "abilCode")
      return {"string", "abilities"};
    if (type == "itemCode")
      return {"string", "items"};
    if (type == "itemList")
      return {"string", "items", true};
    if (type == "unitList")
      return {"string", "units", true};
    if (type == "abilityList" || type == "heroAbilityList")
      return {"string", "abilities", true};
    for (auto name : {"string", "model", "icon", "soundLabel", "pathingTexture", "shadowTexture",
                      "unitSound", "targetList", "techList", "unitRace", "attributeType",
                      "itemClass", "armorType", "char", "intList", "stringList", "modelList",
                      "weaponType", "attackType", "orderString"})
      if (type == name)
        return {"string"};
    return {};
  }
} // namespace objects
