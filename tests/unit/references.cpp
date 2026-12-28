#include "objects/source.h"
#include <cassert>
#include <iostream>
using namespace objects;

int main() {
  {
    Source source;
    Database live;
    Key t{Kind::Upgrade, "R000"}, spell{Kind::Ability, "same"}, unit{Kind::Unit, "same"};
    source.tables["UpgradeEffectMetaData"]["levc"] =
        {{"effectid","rlev"},{"datatype","Code"},{"type","abilCode"}};
    source.tables["UpgradeEffectMetaData"]["ttma"] =
        {{"effectid","rtma"},{"datatype","Code"},{"type","unitCode"}};
    source.tables["UnitMetaData"]["ures"] = {{"type", "upgradeList"}};
    live[t].fields[{"gef2"}] = {Value::String, "rlev"};
    live[t].fields[{"gco2"}] = {Value::String, "same"};
    live[unit].fields[{"ures"}] = {Value::String, t.id};
    ReferenceIndex index;
    auto depends = [&](Key key) {
      Database next = live;
      next[key].fields[{"name"}] = {Value::String, "changed"};
      return index.prepare(source, live, next).changes.consumers;
    };
    assert(depends(t) == std::set<Key>{unit});
    assert(depends(spell) == std::set<Key>{t} && depends(unit).empty());
    auto next = live;
    next[t].fields[{"gef2"}] = {Value::String, "rtma"};
    index.accept(live, index.prepare(source, live, next));
    assert(depends(unit) == std::set<Key>{t} && depends(spell).empty());
  }
  Source s;
  const Key foot{Kind::Unit, "hfoo"}, child{Kind::Unit, "z000"}, hall{Kind::Unit, "hall"};
  const Key a{Kind::Ability, "A000"}, b{Kind::Ability, "A001"};
  s.ids[Kind::Unit] = {foot.id, hall.id};
  s.ids[Kind::Ability] = {a.id, b.id};
  s.tables["UnitMetaData"]["uabi"] =
      {{"slk", "UnitAbilities"}, {"field", "abilList"}, {"type", "abilityList"}};
  s.tables["UnitMetaData"]["utub"] = {{"type", "string"}};
  s.tables["UnitMetaData"]["utra"] = {{"type", "unitList"}};
  s.tables["AbilityMetaData"]["summ"] =
      {{"type", "unitCode"}, {"repeat", "1"}, {"data", "2"}};
  s.tables["UnitAbilities"][foot.id]["abillist"] = " A000, A000 , A001 ";
  s.map[hall].fields[{"utra"}] = {Value::String, child.id};
  s.map[hall].fields[{"utub"}] = {Value::String, a.id};

  ReferenceIndex index;
  Database live;
  live[child].base = foot.id;
  live[foot].fields[{"uabi"}] = {Value::String, b.id};
  live[a].fields[{"alev"}] = {Value::Integer, 1};
  live[a].fields[{"summ", 2, 2}] = {Value::String, child.id};
  auto consumers = [&](const Key& key) {
    auto edits = live;
    edits[key].fields[{"name"}] = {Value::String, std::string("changed")};
    return index.prepare(s, live, std::move(edits)).changes.consumers;
  };

  // Inheritance uses stock, not the parent's patch. Ignore tooltips and
  // transitive references. The second ability level is still inactive.
  assert(consumers(a) == std::set<Key>{child});
  assert(consumers(child) == std::set<Key>{hall});
  assert(consumers({Kind::Unit, a.id}).empty());

  Database draft = live;
  draft[child].fields[{"uabi"}] = {Value::String, b.id};
  draft[a].fields[{"alev"}] = {Value::Integer, 2};
  auto preview = index.prepare(s, live, draft);
  // Both ends change together. Include the old child -> a and new a -> child.
  assert(preview.changes.consumers == (std::set<Key>{child, a, hall}));
  assert(consumers(a) == std::set<Key>{child});
  assert(consumers(child) == std::set<Key>{hall});
  index.accept(live, std::move(preview));
  assert(consumers(a).empty());
  assert(consumers(child) == (std::set<Key>{hall, a}));
  assert(consumers(b) == (std::set<Key>{foot, child}));

  // Undo a sparse override, keep duplicate and cyclic references one hop.
  draft[child].fields.clear();
  index.accept(live, index.prepare(s, live, draft));
  assert(consumers(a) == std::set<Key>{child});
  assert(consumers(child) == (std::set<Key>{hall, a}));

  // A reference may precede its target. A rejected rebase cannot leak.
  draft[child].base = "hall";
  auto rejected = index.prepare(s, live, draft);
  assert(!rejected.preservesIdentities(s, live));
  assert(consumers(a) == std::set<Key>{child});
  const Key future{Kind::Unit, "z001"};
  Database patch;
  patch[hall].fields[{"utra"}] = {Value::String, future.id};
  index.accept(live, index.prepare(s, live, live, patch));
  draft = live;
  draft[future].base = foot.id;
  assert(index.prepare(s, live, draft).changes.consumers == std::set<Key>{hall});
  assert(consumers(child) == std::set<Key>{a});
  // Once registered, later changes to that target still find the hall.
  index.accept(live, index.prepare(s, live, draft));
  assert(consumers(future) == std::set<Key>{hall});
  assert(consumers(a) == (std::set<Key>{child, future}));

  // Another World may reuse the rawcodes with unrelated definitions.
  ReferenceIndex other;
  auto separate = Database{};
  separate[a].fields[{"alev"}] = {Value::Integer, 3};
  assert(other.prepare(s, {}, separate).changes.consumers == std::set<Key>{foot});
  std::cout << "incremental reference index OK\n";
}
