#include "objects/source.h"
#include "objects/snapshot.h"
#include "objects/snapshot_codec.h"
#include <cassert>
#include <iostream>
using namespace objects;

int main() {
  static_assert(rawcode::toEngine("hfoo") == 0x68666f6f);
  static_assert(rawcode::toEngine("foo") == 0 && rawcode::toEngine("hfooo") == 0);
  static_assert(rawcode::toEngine("\x80\x01\xfe\xff") == static_cast<int>(0x8001feffu));
  static_assert(std::string_view(rawcode::fromEngine(0x72617436).data()) == "rat6");
  assert(rawcode::toWire("hfoo") == 0x6f6f6668);
  assert(rawcode::fromWire(rawcode::toWire("AHhb")) == "AHhb");
  assert(rawcode::toWire("") == 0);
  {
    Source source;
    source.ids[Kind::Ability].insert("AHbz");
    source.tables["AbilityData"]["AHbz"]["levels"] = "3";
    source.tables["AbilityMetaData"]["alev"] = {{"field", "levels"}, {"slk", "AbilityData"}, {"type", "int"}};
    const Key copy{Kind::Ability, "Q000"};
    Database draft, parsed;
    draft[copy].base = "AHbz";
    assert(source.baseId({}, copy).empty() && source.baseId(draft, copy) == "AHbz");
    std::string file;
    for (auto word : {2, 0, 0}) wire::Word(file, word);
    assert(wire::Merge(file, wire::encode(source, draft, copy.kind), copy.kind));
    assert(wire::Merge(file, {}, copy.kind, nullptr, &parsed));
    assert(std::get<int32_t>(parsed.at(copy).fields.at({"alev"}).data) == 3);
    assert(draft.at(copy).fields.empty());
    assert(snapshot::decode({}, snapshot::encode({}, {}, draft)) == draft);
  }
  Source s;
  auto read = [](const std::string& path) -> std::string {
    if (path == "Units\\UnitMetaData.slk")
      return R"(C;X1;Y1;K"ID"
C;X2;K"field"
C;X3;K"slk"
C;X4;K"type"
C;X5;K"index"
C;X6;K"useItem"
C;X7;K"useUnit"
C;X1;Y2;K"ua1b"
C;X2;K"dmgplus1"
C;X3;K"UnitWeapons"
C;X4;K"int"
C;X1;Y3;K"unam"
C;X2;K"Name"
C;X3;K"Profile"
C;X4;K"string"
C;X5;K0
C;X6;K1
C;X7;K1
C;X1;Y4;K"umdl"
C;X2;K"file"
C;X3;K"UnitUI"
C;X4;K"model"
C;X1;Y5;K"igol"
C;X2;K"goldcost"
C;X3;K"ItemData"
C;X4;K"int"
C;X6;K1
)";
    if (path == "Units\\ItemStrings.txt")
      return "[rat6]\r\nName=Claws\r\n";
    if (path == "Units\\ItemData.slk")
      return R"(C;X1;Y1;K"ID"
C;X2;K"goldcost"
C;X1;Y2;K"rat6"
C;X2;K125
)";
    if (path == "Units\\HumanUnitStrings.txt")
      return "[hfoo]\r\nName=\"Footman, Elite\",Other\r\n[hfoo]\r\nName=Later\r\n[hpea]\r\nName=Peasant \r\n";
    if (path.ends_with(".txt"))
      return {};
    return R"(C;X1;Y1;K"ID"
C;X2;K"dmgplus1"
C;X4;K"file"
C;X1;Y2;K"hfoo"
C;X2;K11
C;X4;K"x;;y"
F;Y3;X1
C;K"hpea"
F;P0;FG0R;X2
C;K0
)";
  };
  assert(s.load(read));
  Key parent{Kind::Unit, "hfoo"}, child{Kind::Unit, "hE51"}, mod{Kind::Unit, "hE52"};
  Field attack{"ua1b"};
  s.map[parent].fields[attack] = {Value::Integer, 37};
  s.map[child].base = parent.id;
  Database d;
  d[mod].base = parent.id;
  auto get = [&](Key key, Field f) { return s.get(d, key, f).value().data; };
  Key item{Kind::Item, "I001"};
  s.map[item].base = "rat6";
  assert(std::get<int>(get(item, {"igol"})) == 125);
  assert(std::get<std::string>(get(item, {"unam"})) == "Claws");
  assert(std::get<int>(get(parent, attack)) == 37);
  assert(std::get<int>(get(child, attack)) == 11);
  assert(std::get<int>(get(mod, attack)) == 11);
  assert(std::get<int>(get({Kind::Unit, "hpea"}, attack)) == 0);
  assert(std::get<std::string>(get({Kind::Unit, "hpea"}, {"unam"})) == "Peasant ");
  assert(!s.get(d, parent, {"none"}));
  assert(!s.get(d, {Kind::Unit, "hpea"}, {"umdl"}));
  assert(std::get<std::string>(get(child, {"unam"})) == "Footman, Elite");
  assert(std::get<std::string>(get(child, {"umdl"})) == "x;y");
  d[parent].fields[attack] = {Value::Integer, 22};
  assert(std::get<int>(get(parent, attack)) == 22);
  assert(std::get<int>(get(mod, attack)) == 11);
  d.clear();
  assert(std::get<int>(get(parent, attack)) == 37);
  // These are independent comparisons, each with its own live baseline.
  auto planFrom = [&](const Database& before, const Database& after, const Database& overlay = {}) {
    return ReferenceIndex{}.prepare(s, before, after, overlay);
  };
  Database old, next;
  next[parent].fields[attack] = {Value::Integer, 37};
  assert(planFrom(old, next).changes.modified.empty()); // identical to the map patch
  next[parent].fields[attack] = {Value::Integer, 11};
  assert(planFrom(next, old).changes.modified.contains(parent));
  Key ability{Kind::Ability, "Argl"};
  s.tables["UnitMetaData"]["uabi"] =
      {{"field", "abilList"}, {"slk", "UnitAbilities"}, {"type", "abilityList"}};
  s.tables["UnitAbilities"]["hfoo"]["abillist"] = "Abcd, Argl";
  old[mod].base = next[mod].base = parent.id;
  s.tables["UnitMetaData"]["iabi"] = {{"field", "abilList"}, {"slk", "ItemData"},
                                      {"type", "abilityList"}, {"useitem", "1"}};
  s.tables["ItemData"]["rat6"]["abillist"] = "Argl";
  old[mod].fields[{"uabi"}] = {Value::String, std::string("Argl")};
  next[mod].fields[{"uabi"}] = {Value::String, std::string("Abcd")};
  next[ability].fields[{"Rtn1", 1, 1}] = {Value::Integer, 0};
  auto plan = planFrom(old, next).changes;
  assert(plan.added.empty() && plan.removed.empty() && plan.rebased.empty() && plan.modified.contains(ability));
  assert(plan.consumers.contains(item) && plan.consumers.contains({Kind::Item, "rat6"}));
  assert(plan.consumers.contains(parent) && plan.consumers.contains(child));
  assert(plan.consumers.contains(mod) && planFrom(next, old).changes.consumers.contains(mod));
  next[mod].base = "hpea";
  assert(planFrom(old, next).changes.rebased.contains(mod));
  old.erase(mod);
  assert(planFrom(old, next).changes.added.contains(mod));
  assert(planFrom(next, old).changes.removed.contains(mod));
  // A new pair is legal. A second claim, deletion or a new parent is not.
  Database pair;
  Key skill{Kind::Ability, "AX01"};
  pair[mod].base = parent.id;
  pair[skill].base = "hpea"; // fixture sheets share the same stock IDs
  assert(planFrom({}, pair).preservesIdentities(s, {}));
  assert(planFrom(pair, pair).preservesIdentities(s, pair));
  assert(!planFrom(pair, {}).preservesIdentities(s, pair));
  auto conflict = pair;
  conflict[mod].base = "hpea";
  assert(!planFrom(pair, conflict).preservesIdentities(s, pair));
  conflict[mod].base = "XXXX";
  assert(!planFrom({}, conflict).preservesIdentities(s, {}));
  conflict = pair;
  conflict[{Kind::Ability, mod.id}].base = "hpea";
  assert(!planFrom({}, conflict).preservesIdentities(s, {}));
  conflict = pair;
  conflict[{Kind::Ability, child.id}].base = "hpea";
  assert(!planFrom({}, conflict).preservesIdentities(s, {}));
  s.profileValues["AX01"]["name"] = {"reserved"};
  assert(!planFrom({}, pair).preservesIdentities(s, {}));
  s.profileValues.clear();
  Database stage, runtime;
  stage[parent].fields[attack] = {Value::Integer, 100};
  runtime[parent].fields[attack] = {Value::Integer, 170};
  auto live = planFrom({}, stage, runtime).edits;
  stage[parent].fields[attack] = {Value::Integer, 120};
  assert(planFrom(live, stage, runtime).changes.modified.empty());
  auto undo = planFrom(live, stage);
  assert(undo.changes.modified.contains(parent));
  assert(undo.edits == stage && live == runtime);
  // Identical rawcodes in different files must never collide. W3A carries
  // level and column words, whereas the W3U record is unindexed.
  Database edits, decoded;
  edits[{Kind::Unit, "same"}].fields[{"ua1b"}] = {Value::Integer, 17};
  edits[{Kind::Ability, "same"}].fields[{"Rtn1", 3, 1}] = {Value::Integer, 42};
  Key sameItem{Kind::Item, "same"};
  edits[sameItem].fields[{"igol"}] = {Value::Integer, 317};
  Key research{Kind::Upgrade, "same"};
  edits[research].fields[{"gnam", 2, 0}] = {Value::String, "Dragon II"};
  ByKind<std::string> files;
  for (auto& spec : families) {
    auto kind = spec.kind;
    auto& bytes = files[kind];
    for (auto word : {2, 0, 0}) wire::Word(bytes, word);
    auto records = wire::encode(s, edits, kind);
    assert(records.size() == 1 && wire::Merge(bytes, records, kind));
    assert(wire::Merge(bytes, {}, kind, nullptr, &decoded));
  }
  assert(files[Kind::Ability].size() == files[Kind::Unit].size() + 8);
  assert(files[Kind::Item].size() == files[Kind::Unit].size());
  assert(decoded == edits);
  auto techSave = snapshot::encode({}, {}, edits);
  assert(techSave.starts_with("SHW3/4/") && snapshot::decode({}, techSave) == edits);
  assert(!snapshot::decode({}, techSave.substr(0, techSave.size() - 1)));
  edits.erase(research);
  edits.erase(sameItem);
  packages::Plan packagesInOrder(2);
  packagesInOrder[0].id = "forge";
  packagesInOrder[0].version = "1.0.0";
  packagesInOrder[1].id = "other";
  packagesInOrder[1].version = "1.0.0";
  Database initial;
  initial[{Kind::Unit, "hfoo"}].fields[{"unam"}] = {Value::String, "Initial"};
  edits[{Kind::Ability, "Q000"}].base = "Adef";
  edits[{Kind::Unit, "z000"}].base = "hrif";
  edits[{Kind::Unit, "z000"}].fields[{"unam"}] = {Value::String, "Iron Ranger"};
  auto liveEdits = planFrom({}, initial, edits).edits;
  // Each v2 section has a length prefix and at least the 12-byte File header.
  auto empty = snapshot::encode(packagesInOrder, {}, {});
  assert(empty.size() == snapshot::header(packagesInOrder).size() + 3 * (4 + 12));
  auto saved = snapshot::encode(packagesInOrder, initial, liveEdits);
  {
    Key spell{Kind::Ability, "Q000"};
    Field mana{"amcs", 1, 0};
    Overlay overlay{spell, {{mana, {Value::Integer, 31}}}};
    AbilityBindings overrides{{0x100000002, {0x200000001, overlay}}, {3, {4, overlay}}};
    auto bytes = snapshot::encode(packagesInOrder, initial, liveEdits, overrides);
    AbilityBindings loaded;
    assert(snapshot::decode(packagesInOrder, bytes, &loaded) == edits && loaded == overrides);
    assert(!snapshot::decode(packagesInOrder, bytes));
    ItemTints colors{{0x1000000ab, {0x70686561, 0xab000000, 0xff000000}}};
    auto withTech = liveEdits;
    withTech[research].fields[{"gnam", 2, 0}] = {Value::String, "Dragon II"};
    auto fourth = snapshot::encode(packagesInOrder, initial, withTech, overrides);
    auto expected = edits;
    expected[research] = withTech.at(research);
    assert(snapshot::decode(packagesInOrder, fourth, &loaded) == expected && loaded == overrides);
    auto mixed = snapshot::encode(packagesInOrder, initial, liveEdits, overrides, colors);
    ItemTints restored;
    assert(snapshot::decode(packagesInOrder, mixed, &loaded, &restored) == edits);
    assert(restored == colors && loaded == overrides);
    assert(!snapshot::decode(packagesInOrder, mixed, &loaded));
    for (size_t n = 0; n < mixed.size(); ++n)
      assert(!snapshot::decode(packagesInOrder, std::string_view(mixed).substr(0, n), &loaded, &restored));
    GrantOverrides grants{{{colors.begin()->first, 0}, overlay}, {{colors.begin()->first, 1}, overlay}};
    GrantOverrides decoded;
    auto affixes = snapshot::encode(packagesInOrder, initial, liveEdits, overrides, colors, grants);
    assert(!affixes.empty() && !snapshot::decode(packagesInOrder, affixes, &loaded, &restored));
    assert(snapshot::decode(packagesInOrder, affixes, &loaded, &restored, &decoded) == edits);
    assert(decoded == grants && loaded == overrides && restored == colors);
    auto duplicate = affixes;
    auto pos = duplicate.rfind("grnt");
    assert(pos != std::string::npos);
    duplicate[pos + 12] = 0;
    assert(!snapshot::decode(packagesInOrder, duplicate, &loaded, &restored, &decoded));
    for (size_t n = 0; n < affixes.size(); ++n)
      assert(!snapshot::decode(packagesInOrder, std::string_view(affixes).substr(0, n), &loaded, &restored, &decoded));
    assert(decoded == grants);
    GrantOrder order(4);
    order.erase(0, 1);
    assert(order.tokens[0] == 1 && order.tokens[1] == 4);
    order.erase(1, 1);
    assert(order.tokens[1] == 5);
    auto moved = grants;
    auto tag = colors.begin()->first;
    assert(eraseGrant(moved, tag, 0, 1) && moved.size() == 1 && moved.contains({tag, 0}));
    assert(eraseGrant(moved, tag, 0, 0) && moved.empty());
    assert(!eraseGrant(moved, tag, 0, 0));
    GrantLists lists{{123, {1, ""}}, {456, {2, "AIt6,AIt6"}}}, restoredLists;
    auto roster = snapshot::encode(packagesInOrder, initial, liveEdits, overrides, colors, grants, lists);
    assert(snapshot::decode(packagesInOrder, roster, &loaded, &restored, &decoded, &restoredLists) == edits);
    assert(restoredLists == lists && decoded == grants);
    assert(!snapshot::decode(packagesInOrder, roster, &loaded, &restored, &decoded));
    roster[roster.rfind("glst") + 24] = 'X';
    assert(!snapshot::decode(packagesInOrder, roster, &loaded, &restored, &decoded, &restoredLists));
    lists[456].text = "AIt6,";
    assert(snapshot::encode(packagesInOrder, initial, liveEdits, overrides, colors, grants, lists).empty());
    colors.begin()->second.mask = 0;
    assert(snapshot::encode(packagesInOrder, initial, liveEdits, overrides, colors).empty());
    auto familyAt = saved.size() + sizeof(uint32_t); // public sections + instance count
    assert(bytes.substr(familyAt, 4) == ".w3a");
    for (auto wrong : {".w3u", ".w3t", ".xyz"}) {
      auto bad = bytes;
      bad.replace(familyAt, 4, wrong);
      assert(!snapshot::decode(packagesInOrder, bad, &loaded));
      assert(loaded == overrides);
    }
    Overlay item{sameItem, {{{"igol"}, {Value::Integer, 42}}}};
    assert(snapshot::encode(packagesInOrder, initial, liveEdits, {{3, {4, item}}}).empty());
    Candidate itemChange;
    itemChange.changes.modified.insert(sameItem);
    itemChange.edits[sameItem].fields[{"igol"}] = {Value::Integer, 84};
    Database before{{sameItem, Definition{"", item.fields}}};
    assert(!item.affected({}, before, itemChange));
    itemChange.edits[sameItem].fields[{"ilum"}] = {Value::Integer, 1};
    assert(item.affected({}, before, itemChange));
    for (size_t n = 0; n < bytes.size(); ++n)
      assert(!snapshot::decode(packagesInOrder, std::string_view(bytes).substr(0, n), &loaded));
    assert(!snapshot::decode(packagesInOrder, bytes + "x", &loaded));
    Candidate next;
    next.edits = liveEdits;
    next.changes.modified.insert(spell);
    next.edits[spell].fields[mana] = {Value::Integer, 53};
    assert(!overlay.affected({}, liveEdits, next));
    next.edits[spell].fields[{"acdn", 1, 0}] = {Value::Unreal, 12.f};
    assert(overlay.affected({}, liveEdits, next));
    next.edits = liveEdits;
    next.changes.consumers.insert(spell);
    assert(overlay.affected({}, liveEdits, next));
  }
  initial[sameItem] = decoded.at(sameItem);
  assert(snapshot::encode(packagesInOrder, initial, initial) == empty);
  liveEdits[sameItem] = initial.at(sameItem);
  assert(snapshot::encode(packagesInOrder, initial, liveEdits) == saved);
  liveEdits[sameItem].fields[{"igol"}] = {Value::Integer, 42};
  // A v1 save ends after W3A. Missing W3T must still fail for v2.
  auto legacy = saved.substr(0, saved.size() - (4 + 12));
  assert(!snapshot::decode(packagesInOrder, legacy));
  legacy.replace(0, 7, "SHW3/1/");
  assert(snapshot::decode(packagesInOrder, legacy) == edits);
  assert(!snapshot::decode(packagesInOrder, legacy + "x"));
  edits[sameItem] = liveEdits.at(sameItem);
  edits[{Kind::Item, "I000"}].base = "rat6";
  liveEdits[{Kind::Item, "I000"}].base = "rat6";
  saved = snapshot::encode(packagesInOrder, initial, liveEdits);
  assert(saved.starts_with("SHW3/2/"));
  auto packed = snapshot::pack(saved);
  assert(snapshot::unpack(packed) == saved);
  for (size_t i = 0; i < packed.size(); ++i)
    assert(!snapshot::unpack(std::string_view(packed).substr(0, i)));
  assert(!snapshot::unpack(packed + "AAAA"));
  packed[packed.size() / 2] = '!';
  assert(!snapshot::unpack(packed));
  std::string full(snapshot::limit, '\0');
  uint32_t rng = 1;
  for (auto& c : full) {
    rng = rng * 1664525u + 1013904223u;
    c = static_cast<char>(rng >> 24);
  }
  auto large = snapshot::pack(full);
  assert(large.size() > full.size() && large.size() <= 1024 * 1984);
  assert(snapshot::unpack(large) == full);
  assert(snapshot::pack(full + "x").empty());
  assert(!saved.empty() && snapshot::decode(packagesInOrder, saved) == edits);
  for (size_t n = 0; n < saved.size(); ++n)
    assert(!snapshot::decode(packagesInOrder, std::string_view(saved).substr(0, n)));
  assert(!snapshot::decode(packagesInOrder, saved + "x"));
  std::swap(packagesInOrder[0], packagesInOrder[1]);
  assert(!snapshot::decode(packagesInOrder, saved));
  std::swap(packagesInOrder[0], packagesInOrder[1]);
  packagesInOrder[0].version = "2.0.0";
  assert(!snapshot::decode(packagesInOrder, saved));
  std::cout << "source lookup OK\n";
}
