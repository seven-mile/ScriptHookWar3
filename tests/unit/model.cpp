// No game assets required. Exercise the production Lua bridge.
#include "../../lua/object_data.h"
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
using namespace objects;
namespace fs = std::filesystem;
int main() {
  Source s;
  s.ids[Kind::Unit] = {"hkni", "hM01"};
  s.ids[Kind::Ability] = {"AHhb"};
  auto& m = s.tables["UnitMetaData"];
  auto field = [](const char* id, const char* name, const char* type) {
    return Source::Row{{"id", id}, {"field", name}, {"type", type}, {"slk", "UnitBalance"}};
  };
  m["uhpm"] = field("uhpm", "HP", "int");
  m["ubdg"] = field("ubdg", "isbldg", "bool");
  m["uabi"] = field("uabi", "abilList", "abilityList");
  s.tables["UnitBalance"]["hkni"] = {{"hp", "835"}, {"isbldg", "0"}};
  s.tables["AbilityData"]["AHhb"] = {{"code", "AHhb"}};
  s.tables["AbilityMetaData"]["Hhb1"] = field("Hhb1", "Data", "unreal");
  auto& heal = s.tables["AbilityMetaData"]["Hhb1"];
  heal["repeat"] = "4";
  heal["data"] = "1";
  heal["usespecific"] = "AHhb";
  Key k{Kind::Unit, "hkni"}, child{Kind::Unit, "hM01"}, a{Kind::Ability, "AHhb"};
  s.map[child].base = "hkni";
  s.map[child].fields[{"uhpm"}] = {Value::Integer, 900};
  auto dir =
      fs::temp_directory_path() /
      ("shw3-model-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  if (!fs::create_directory(dir))
    return 1;
  fs::create_directory(dir / "mod");
  std::ofstream(dir / "mod" / "mod.toml") << "id = \"mod\"\nversion = \"1.0.0\"\n";
  auto file = dir / "mod" / "data.lua";
  Database d;
  std::string e;
  auto run = [&](const char* code) {
    std::ofstream out(file);
    out << code;
    out.close();
    assert(out);
    return evaluate(dir, d, e, &s);
  };
  auto script = R"(
    local k=data.units.hkni
    local stats=k.life
    k.life.max=k.life.max*2
    k.life.max=k.life.max+1
    assert(stats.max==1671 and k.hp==1671 and k.uhpm==1671)
    assert(objects.unit("hkni"):get("uhpm")==1671)
    assert(k.isbldg==false)
    local child=data.units.hM01
    local c=child:clone("hC01")
    child.life.max=1000
    assert(c.life.max==900 and child.life.max==1000)
    assert(k:derive("hC02").life.max==835)
    local a=data.abilities.AHhb
    k.abilities:append(a)
    assert(k.abilities[1]==a)
    child.abilities:append(a)
    child.abilities:remove(a)
    a.levels[2].Hhb1=450.5
    assert(a.levels[2].Hhb1==450.5)
    local f=data.schema.units:field("uhpm")
    f.field="changed"
    assert(data.schema.units:field("uhpm").field=="HP")
  )";
  if (!run(script)) {
    std::cerr << e << "\n";
    return 1;
  }
  assert(s.effective(d, child).base == "hkni");
  assert(std::get<int>(s.map.at(child).fields.at({"uhpm"}).data) == 900);
  auto first = d;
  assert(run(script) && d == first);
  for (auto bad :
       {"data.units.hkni.hp=0.5", "data.units.hkni.isbldg=1",
        "data.units.hkni.abilities:append(data.units.hkni)", "data.abilities.AHhb.Hhb1=10",
        "data.units.hkni.unknown=2", "data.units.hkni:clone('hM01')"})
    assert(!run(bad) && first == d);
  fs::remove(file);
  fs::remove(dir / "mod" / "mod.toml");
  fs::remove(dir / "mod");
  fs::remove(dir);
  std::cout << "model OK\n";
}
