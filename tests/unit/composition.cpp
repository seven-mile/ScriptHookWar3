#include "lua/object_data.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
namespace fs = std::filesystem;

int main() {
  auto root =
      fs::temp_directory_path() /
      ("shw3-composition-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  if (!fs::create_directory(root))
    return 1;
  auto put = [&](const char* name, std::string text) {
    auto path = root / name;
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << text;
    assert(out);
  };
  auto manifest = [](std::string id, std::string fields = "") {
    return "id='" + id + "'\nversion='1.10.0'\n" + fields;
  };
  put("old/objects.lua", "error('retired')");
  put("objects/units.lua", "error('retired')");
  assert(!packages::present(root) && packages::discover(root).empty());
  put("source.lua", "error('loose scripts must not load')");
  put("z/mod.toml", manifest("source", "[assets]\nicon='x.blp'\n[modules]\nhelper='helper.lua'"));
  put("z/assets/x.blp", "test");
  put("z/lua/helper.lua", "return {value=10}");
  put("z/data.lua", R"(
    local a=require("helper")
    assert(a==require("helper") and mod.id=="source")
    leaked = 88
    objects.unit("hfoo"):set("uhpm",a.value)
  )");
  put("z/updates.lua", R"(
    assert(not leaked and mod.stage=="updates.lua")
    local u=objects.unit("hfoo")
    assert(u:get("uhpm")==11)
    u:set("uhpm",22)
  )");
  put("a/mod.toml", manifest("client", "[requires]\nsource='>=1.9.9'\n[optional]\nmissing='*'"));
  put("a/data.lua", R"(
    assert(not leaked and not mods.missing and mods.source=="1.10.0")
    assert(assets.path("icon","source")==[[SHW3\source\icon.blp]])
    local u=objects.unit("hfoo")
    u:set("uhpm",u:get("uhpm")+1)
  )");
  put("a/updates.lua", "objects.unit('hfoo'):set('uhpm',33)");
  put("z/final.lua", "local u=objects.unit('hfoo');u:set('uhpm',u:get('uhpm')+1)");
  put("y/mod.toml", manifest("addon", "after=['client']\nbefore=['tail']"));
  put("x/mod.toml", manifest("tail"));
  auto plan = packages::discover(root);
  assert(plan.size() == 4 && plan[0].id == "source" && plan[1].id == "client" &&
         plan[2].id == "addon" && plan[3].id == "tail");
  objects::Database d;
  std::string err;
  if (!objects::evaluate(plan, d, err)) {
    std::cerr << err << "\n";
    return 1;
  }
  assert(std::get<int>(d.begin()->second.fields.begin()->second.data) == 34);
  auto before = d;
  auto reject = [&](const char* reason) {
    if (objects::evaluate(root, d, err) || d != before || err.find(reason) == err.npos) {
      std::cerr << reason << " got " << err << "\n";
      std::abort();
    }
  };
  auto scripts = [&](std::string fields) {
    put("y/mod.toml", manifest("addon", "[jass]\n" + fields));
  };
  put("y/jass/z.j", "\xef\xbb\xbfglobals\nendglobals\n");
  put("y/jass/start.j", "function Demo takes nothing returns nothing\nendfunction\n");
  scripts("sources=['z.j','start.j']\ninit='Demo'");
  auto entries = packages::discover(root);
  const auto& addon = *std::find_if(entries.begin(), entries.end(), [](auto& p){ return p.id == "addon"; });
  assert(addon.jassInit == "Demo" && addon.jass.size() == 2 &&
         addon.jass[0].bytes == "globals\nendglobals\n" && addon.jass[1].path == "SHW3\\addon\\start.j");
  scripts("sources=[]");
  reject("1-128");
  scripts("sources=['../start.j']");
  reject("filename");
  scripts("sources=['start.j','start.j']");
  reject("duplicate JASS");
  scripts("sources=['start.j']\ninit='main'");
  reject("initializer");
  scripts("sources=['start.j']\ninit='1Bad'");
  reject("initializer");
  scripts("sources=['start.j']\nunrecognized=1");
  reject("unknown jass");
  scripts("sources=['bad.j']");
  put("y/jass/bad.j", "invalid\xff");
  reject("UTF-8");
  put("y/mod.toml", manifest("client"));
  reject("duplicate package");
  put("y/mod.toml", manifest("addon", "[requires]\ngone='*'"));
  reject("missing gone");
  put("y/mod.toml", manifest("addon", "[optional]\nsource='2.0.0'"));
  reject("found 1.10.0");
  put("y/mod.toml", manifest("addon", "before=['source']\nafter=['client']"));
  reject("cycle");
  put("y/mod.toml", manifest("addon", "[assets]\nx='../test'"));
  put("y/assets/test", "x");
  reject("component");
  put("y/mod.toml", manifest("addon", "[modules]\na='a.lua'"));
  put("y/lua/a.lua", "return require('a')");
  put("y/data.lua", "require('a')");
  reject("module cycle");
  put("y/data.lua", "assets.path('icon','source')");
  reject("undeclared");
  put("y/data.lua", "require('helper')");
  reject("unknown package module");
  put("y/data.lua", "error('reject all')");
  reject("reject all");
  put("y/data.lua", "");
  put("y/main.lua", "return function(");
  reject("main.lua");
  fs::remove_all(root);
  std::cout << "Package plans, stages, module isolation, asset scope and rejection OK\n";
}
