#include "lua/compile.h"
#include "lua/object_data.h"
#include "packages/plan.h"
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
  {
    put("z/assets/source.j", "\xef\xbb\xbfglobals\ninteger array MyArray\nendglobals\n");
    put("z/mod.toml", manifest("source", "[assets]\ncode='source.j'\n[modules]\nhelper='helper.lua'"));
    put("z/compile.lua", R"(
      local d = compiler.lookup("Existing")
      assert(d.name == "Existing" and d.kind == "native" and not compiler.lookup("existing"))
      d.kind = "type"
      assert(compiler.lookup("Existing").kind == "native")
      assert(mod.stage=="compile.lua" and not data and not io and not game)
      assert(require("helper").value==10)
      return {sources={assets.read("code"), "function Demo takes nothing returns nothing\nendfunction"},init="Demo"}
    )");
    put("a/compile.lua", R"(
      assert(compiler.lookup("Demo").kind == "function" and compiler.lookup("MyArray").kind == "global")
      assert(assets.read("code","source"):find("globals"))
      return {sources={"globals\ninteger Count = "..(5+6).."\nendglobals"}}
    )");
    auto test = packages::discover(root);
    using packages::Declaration;
    packages::Declarations symbols{{"Existing", Declaration::Native}};
    packages::Compilation ok;
    auto library = ok.next(test, symbols);
    assert(library.size() == 2 && library.front().bytes.starts_with("globals") && ok.included.empty());
    symbols.emplace("Demo", Declaration::Function);
    symbols.emplace("MyArray", Declaration::Global);
    auto client = ok.next(test, symbols);
    assert(ok.included.at("source") == "Demo" && client.size() == 1);
    assert(client.front().bytes.find("11") != std::string::npos);
    assert(ok.next(test, symbols).empty() && ok.included.at("client").empty() && ok.diagnostics.empty());
    for (auto collision : {Declaration::Function, Declaration::Global, Declaration::Type}) {
      symbols["Demo"] = collision;
      packages::Compilation skipped;
      assert(skipped.next(test, symbols).empty() && skipped.included.empty());
      assert(skipped.diagnostics.at(1).find("dependency") != std::string::npos);
    }
    symbols.erase("Demo");
    packages::Compilation missing;
    assert(missing.next(test, symbols).size() == 2);
    assert(missing.next(test, symbols).empty() && missing.included.empty());
    assert(missing.diagnostics.front().find("missing initializer") != std::string::npos);
    test.resize(1);
    for (auto invalid : {"return nil", "return {sources={}}", "return {sources={'x',oops=3}}",
                         "return {sources={'x'},init='Existing'}", "return {sources={'x'}, typo='foo'}",
                         "return {sources={'x'},init='main'}", "return {sources={'x'},init='config'}",
                         "return {sources={assets.read('missing')}}", "return {sources={'\\255'}}"}) {
      test[0].compile = invalid;
      packages::Compilation result;
      assert(result.next(test, symbols).empty() && result.included.empty() && !result.diagnostics.empty());
    }
    put("z/mod.toml", manifest("source", "[assets]\nicon='x.blp'\n[modules]\nhelper='helper.lua'"));
    fs::remove(root / "z/compile.lua");
    fs::remove(root / "a/compile.lua");
  }
  auto before = d;
  auto reject = [&](const char* reason) {
    if (objects::evaluate(root, d, err) || d != before || err.find(reason) == err.npos) {
      std::cerr << reason << " got " << err << "\n";
      std::abort();
    }
  };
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
  put("y/main.lua", "return {}");
  put("y/mod.toml", manifest("addon", "console=1"));
  reject("console must be a boolean");
  put("y/mod.toml", manifest("addon", "console=true"));
  assert(std::ranges::count(packages::discover(root), true, &packages::Package::console) == 1);
  put("another/mod.toml", manifest("another", "console=true"));
  reject("console requires main.lua");
  put("another/main.lua", "return {}");
  reject("console already claimed");
  fs::remove_all(root);
  std::cout << "Package plans, stages, module isolation, asset scope and rejection OK\n";
}
