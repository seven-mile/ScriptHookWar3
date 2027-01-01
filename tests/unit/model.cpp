// No game assets required. Exercise the production Lua bridge.
#include "lua/object_data.h"
#include <cassert>
#include "unwind.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <string_view>
#include "lua/api.h"
using namespace objects;
namespace fs = std::filesystem;
// A cold Session edit must fit even when hundreds of fields share DataA..E.
static void inventoryColumns() {
  Source s;
  Database d;
  for (auto id : {"AInv", "Aalt", "Abad"}) {
    s.ids[Kind::Ability].insert(id);
    s.tables["AbilityData"][id]["code"] = "AInv";
  }
  auto& rows = s.tables["AbilityMetaData"];
  rows["alev"] = {{"id", "alev"}, {"field", "levels"}, {"type", "int"}};
  auto column = [&](std::string id, int index, const char* bases) {
    rows[id] = {{"id", id}, {"field", "Data"}, {"data", std::to_string(index)}, {"repeat", "4"},
                {"type", index == 1 ? "int" : "bool"}, {"usespecific", bases}};
  };
  for (int i = 1; i <= 5; ++i) column("inv" + std::to_string(i), i, "AInv");
  for (int i = 100; i < 720; ++i) column("f" + std::to_string(i), i % 5 + 1, "Azzz");
  column("bad1", 1, "Abad"); // Same code, but DataA is ambiguous only on this base.

  auto L = luaL_newstate();
  luaL_openlibs(L);
  auto edit = [&](const char* chunk) {
    lua_settop(L, 0);
    assert(luaL_dostring(L, chunk) == LUA_OK);
    lua_sethook(L, [](lua_State* vm, lua_Debug*) { luaL_error(vm, "instruction limit"); },
                LUA_MASKCOUNT, 200000);
    bool ok = access(L, s, d, true);
    lua_sethook(L, nullptr, 0, 0);
    return ok;
  };
  assert(edit(R"(return function(data)
    local a=data.abilities.AInv:clone()
    a.level_count=6
    for j=1,6 do
      local f=a.levels[j]
      f.DataA=j; f.DataB=true; f.DataC=true; f.DataD=true; f.DataE=true
    end
    for j=1,6 do
      local f=a.levels[j]
      assert(f.inv1==j and f.dataa==j and f.DataB and f.DataC and f.DataD and f.DataE)
    end
    cloneId=a.id
  end)"));
  assert(edit(R"(return function(data)
    local alt=data.abilities.Aalt.levels[1]
    alt.DataA=42
    local fields=data.schema.abilities:fields(alt)
    assert(#fields==5 and fields[1].id=="inv1" and fields[5].id=="inv5")
    fields[1].field="changed"
    assert(data.schema.abilities:field("inv1").field=="Data")
    assert(#data.schema.abilities:fields(data.abilities.Aalt)==1)
    assert(alt.inv1==42 and data.abilities[cloneId].levels[1].DataA==1)
  end)"));
  assert(!edit("return function(data) data.abilities.AInv.DataA=1 end"));
  assert(std::string_view(lua_tostring(L, -1)).find("wrong level for inv1") != std::string_view::npos);
  for (int i = 0; i < 2; ++i) {
    assert(!edit("return function(data) data.abilities.Abad.levels[1].DataA=1 end"));
    assert(std::string_view(lua_tostring(L, -1)).find("ambiguous column DataA") != std::string_view::npos);
  }
  lua_close(L);
}

int main(int argc, char** argv) {
  inventoryColumns();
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
  s.ids[Kind::Item] = {"rat6"};
  m["usei"] = field("usei", "Sellitems", "itemList");
  m["iabi"] = field("iabi", "abilList", "abilityList");
  m["ihtp"] = field("ihtp", "HP", "int");
  for (auto id : {"iabi", "ihtp"}) {
    m[id]["useitem"] = "1";
    m[id]["slk"] = "ItemData";
  }
  s.tables["ItemData"]["rat6"] = {{"hp", "75"}};
  s.tables["UnitBalance"]["hkni"] = {{"hp", "835"}, {"isbldg", "0"}};
  s.tables["AbilityData"]["AHhb"] = {{"code", "AHhb"}};
  s.tables["AbilityMetaData"]["Hhb1"] = field("Hhb1", "Data", "unreal");
  s.ids[Kind::Upgrade] = {"Rhme"};
  m["upgr"] = field("upgr", "upgrades", "upgradeList");
  m["ureq"] = field("ureq", "Requires", "techList");
  m["urqa"] = field("urqa", "Requiresamount", "intList");
  auto& tech = s.tables["UpgradeMetaData"];
  tech["greq"] = m["ureq"];
  tech["grqc"] = m["urqa"];
  for (auto id : {"greq", "grqc"}) {
    tech[id]["id"] = id;
    tech[id]["slk"] = "Profile";
    tech[id]["repeat"] = "1";
  }
  for (auto [id, name, type] : {std::tuple{"gef1", "effect1", "upgradeEffect"},
                               {"gba1", "base1", "unreal"}, {"gmo1", "mod1", "unreal"},
                               {"gco1", "code1", "string"}, {"gnam", "Name", "string"}}) {
    tech[id] = field(id, name, type);
    tech[id]["slk"] = "UpgradeData";
  }
  tech["gnam"]["slk"] = "Profile";
  tech["gnam"]["repeat"] = "1";
  s.tables["UpgradeProfile"]["Rhme"]["name"] = "Iron,Steel";
  s.tables["UpgradeData"]["Rhme"] = {{"effect1", "ratd"}, {"base1", "2"}};
  auto& types = s.tables["UpgradeEffectMetaData"];
  types["atdb"] = {{"effectid","ratd"},{"datatype","Base"},{"type","int"}};
  types["levc"] = {{"effectid","rlev"},{"datatype","Code"},{"type","abilCode"}};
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
    local tech=data.upgrades.Rhme:clone("RZ01")
    k.upgrades={tech}
    local req=k.requirements
    k.requirements={{target=tech,amount=2},{target=data.units.hM01}}
    assert(k.ureq=="RZ01,hM01" and k.urqa=="2,1" and req[1].target==tech)
    k.urqa="3"
    assert(req[2].amount==3)
    tech.levels[2].requirements=req
    req:append{target="TALT"}
    req:remove(tech)
    assert(#req==2 and req[2].target=="TALT" and k.urqa=="3,1")
    assert(tech.levels[2].greq=="RZ01,hM01" and tech.levels[2].requirements[2].amount==3)
    k.requirements={}
    assert(#req==0)
    assert(k.upgr[1]==tech and tech.levels[2].name=="Steel")
    tech.levels[2].name="Dragon"
    assert(tech.levels[2].gnam=="Dragon")
    local slot=tech.effects[1]
    assert(slot.kind=="ratd" and slot.base==2 and #tech.effects==4)
    slot.base=7
    assert(tech.gba1==7)
    tech.effects[1]={kind="rlev",code=a}
    assert(slot==tech.effects[1] and slot.code==a and tech.gco1=="AHhb" and tech.gba1==0)
    tech.effects[1]=nil
    assert(slot.kind==nil and slot.code==nil)
    local item=data.items.rat6:clone("Ieq1")
    assert(item.hp==75 and not data.schema.units:field("ihtp"))
    assert(not data.schema.items:field("uhpm"))
    item.abilities={a}
    k.sells:append(item)
    assert(k.sells[1]==item and item.abilities[1]==a)
    local list=k.abilities
    list:append(a)
    assert(list[1]==a and k.uabi[1]==a)
    objects.unit("hkni"):set("uabi","_,-")
    assert(#list==0 and list[1]==nil)
    k.uabi={a}
    assert(list[1]==a)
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
       {"data.upgrades.Rhme.effects[1].base=1.25",
        "data.upgrades.Rhme.effects[1]={kind='rlev',code=data.units.hkni}",
        "data.units.hkni.requirements={{target=data.abilities.AHhb}}",
        "data.units.hkni.requirements:append{target=data.units.hM01,amount=0}",
        "data.units.hkni.upgrades:append(data.items.rat6)",
        "data.units.hkni.sells:append(data.abilities.AHhb)", "data.items.rat6.uhpm=42",
        "data.units.hkni.hp=0.5", "data.units.hkni.isbldg=1",
        "data.units.hkni.abilities:append(data.units.hkni)", "data.abilities.AHhb.Hhb1=10",
        "data.units.hkni.unknown=2", "data.units.hkni:clone('hM01')"})
    assert(!run(bad) && first == d);
  // Session callbacks reuse the same VM. Never let a retained proxy refer
  // to another transaction, even when it addresses the very same rawcode.
  auto L = luaL_newstate();
  luaL_openlibs(L);
  lua_pushnil(L);
  lua_setglobal(L, "setmetatable");
  auto access = [&](bool edit, const char* body) {
    lua_settop(L, 0);
    std::string chunk = std::string("return function(data) ") + body + " end";
    assert(luaL_dostring(L, chunk.c_str()) == LUA_OK);
    bool ok = objects::access(L, s, d, edit);
    assert(lua_gettop(L) == 2);
    return ok;
  };
  s.ids[Kind::Unit].insert("Hpal");
  s.ids[Kind::Ability].insert("z000");
  s.map[{Kind::Unit, "z001"}].base = "hkni";
  s.profileValues["z002"]["name"] = {"taken"};
  assert(access(true, R"(
    assert(_G.data==nil and objects==nil and setmetatable==nil)
    local a=data.units.hM01:clone()
    local b=data.units.hkni:derive()
    assert(a.id=="z003" and b.id=="z004" and data.units[a.id]==a)
    assert(data.units.Hpal:clone().id=="X000")
    local skill=data.abilities.AHhb:clone()
    assert(skill.id=="Q000")
    a.abilities={skill}
    local list,alias=a.abilities,a.uabi
    assert(list[1]==skill and #alias==1)
    local other=data.abilities.AHhb
    alias:append(other)
    assert(#list==2 and list[2]==other)
    a.abilities={skill,other,skill,other}
    assert(#alias==4 and list[3]==skill)
    list:remove(skill)
    assert(#alias==2 and alias[1]==other and alias[2]==other)
    alias:remove(other)
    assert(#list==0 and list[1]==nil)
    list:append(skill)
    assert(#alias==1 and alias[1]==skill)
    retainedList=alias
    local hp=a.life.max
    a.life.max=hp*2
    a.life.max=a.life.max+1
    assert(data.units[a.id].life.max==hp*2+1)
    retained=a
    return a.id
  )"));
  assert(std::string(lua_tostring(L,-1))=="z003");
  lua_gc(L, LUA_GCCOLLECT);
  assert(access(false, R"(
    local ids=data.units:ids()
    assert(ids[1]=="Hpal" and ids[#ids]=="z004")
    ids[1]="poison"
    assert(data.units:ids()[1]=="Hpal")
    assert(data.items:ids()[1]=="Ieq1" and data.upgrades:ids()[1]=="RZ01")
    local fields=data.schema.upgrades:fields(data.upgrades.Rhme.levels[1])
    assert(#fields==3 and fields[1].id=="gnam" and fields[2].id=="greq" and fields[3].id=="grqc")
    oldUnits=data.units
  )"));
  assert(!access(false, "data.schema.units:fields(retained)"));
  assert(!access(false, "data.schema.units:fields(data.items.rat6)"));
  assert(!access(false, "oldUnits:ids()"));
  assert(access(false, "return data.units.z003.abilities[1].id"));
  assert(std::string(lua_tostring(L,-1))=="Q000");
  assert(access(true, R"(
    data.units.z003.life.max=1201
    data.schema.units:field("uhpm").field="poison"
  )"));
  assert(access(false, R"(
    assert(data.units.z003.life.max==1201)
    assert(data.schema.units:field("uhpm").field=="HP")
  )"));
  assert(access(false, "assert(data.units.hkni.sells[1]==data.items.Ieq1)"));
  assert(access(true, R"(
    local blade=data.items.Ieq1:clone()
    assert(blade.id=="I000" and blade.abilities[1]==data.abilities.AHhb)
    blade.hp=42
    assert(blade.hp==42 and data.items.rat6:derive("Ieq2").hp==75)
    data.units.hkni.sells:append(blade)
  )"));
  assert(access(false, "assert(data.units.hkni.sells[2]==data.items.I000 and data.items.I000.hp==42)"));
  auto accepted = d;
  assert(!access(false, "data.items.Ieq1.hp=42"));
  assert(!access(true, R"(
    data.items.I000.hp=1
    data.units.z003.life.max=42
    data.units.z003.life.max=17
    data.units.Hpal:clone("HT99")
    data.units.hkni:derive("hB99")
    error("abort")
  )"));
  assert(d == accepted);
  assert(!access(false, "data.units.z003.hp=1"));
  assert(!access(false, "data.units.z003:clone()"));
  assert(!access(true, "retained.hp=1"));
  assert(!access(false, "return #retainedList"));
  assert(!access(false, "return retainedList[1]"));
  assert(!access(true, "retainedList:append(data.abilities.AHhb)"));
  lua_register(L, "failBinding", unwind::fail);
  for (int i = 0; i < 16; ++i) {
    assert(!access(true, "data.units.z003.life.max=17; failBinding()"));
    assert(d == accepted);
  }
  unwind::verify(16);
  assert(access(false, "assert(data.units.z003.life.max ~= 17)"));
  assert(!access(true, "data.units.z003.hp=0; error('abort')"));
  assert(!access(true, "data.units.z003:clone('Q000')"));
  assert(!access(true, "data.units.z003:derive('hZ99')"));
  assert(d == accepted);
  assert(access(true, "data.units.z003.life.max=1234"));
  assert(access(false, "assert(data.units.z003.life.max==1234)"));
  if (argc > 1) {
    // Exercise the shipped Studio package against the same object model.
    d.clear();
    lua_settop(L, 0);
    lua_pushlightuserdata(L, &s);
    lua_pushlightuserdata(L, &d);
    lua_pushcclosure(L, [](lua_State* vm) -> int {
      auto source = static_cast<Source*>(lua_touserdata(vm, lua_upvalueindex(1)));
      auto db = static_cast<Database*>(lua_touserdata(vm, lua_upvalueindex(2)));
      if (!objects::access(vm, *source, *db, lua_toboolean(vm, 2))) return lua_error(vm);
      return 1;
    }, 2);
    lua_setglobal(L, "access");
    lua_pushstring(L, argv[1]);
    lua_setglobal(L, "root");
    auto test = (fs::path(argv[1]) / "tests/unit/studio.lua").string();
    if (luaL_dofile(L, test.c_str())) {
      std::cerr << lua_tostring(L, -1) << "\n";
      return 1;
    }
  }
  lua_close(L);
  fs::remove(file);
  fs::remove(dir / "mod" / "mod.toml");
  fs::remove(dir / "mod");
  fs::remove(dir);
  std::cout << "model OK\n";
}
