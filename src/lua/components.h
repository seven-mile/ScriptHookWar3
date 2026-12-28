#pragma once
#include "engine/classic/combat.h"
#include "engine/classic/appearance.h"
#include "engine/classic/movement.h"
#include "engine/classic/vital.h"
#include "engine/classic/hero.h"
#include "engine/classic/production.h"
#include "lua/ability.h"
#include "lua/inventory.h"

namespace components {
  // A widget caches its views by logical slot, never by native address.
  enum class View {
    Appearance, Animation, Life, Mana, Movement, Defense, Attack, Weapons, First, Second,
    Hero, Strength, Agility, Intelligence, Inventory, Queue
  };
  constexpr char meta[] = "shw3.component";

  inline int Push(lua_State* L, int owner, View view) {
    owner = lua_absindex(L, owner);
    if (lua_getiuservalue(L, owner, 1) == LUA_TNIL) {
      lua_pop(L, 1);
      lua_newtable(L);
      lua_pushvalue(L, -1);
      lua_setiuservalue(L, owner, 1);
    }
    const auto key = static_cast<int>(view) + 1;
    if (lua_rawgeti(L, -1, key) == LUA_TNIL) {
      lua_pop(L, 1);
      auto* slot = static_cast<View*>(lua_newuserdatauv(L, sizeof(View), 1));
      *slot = view;
      luaL_setmetatable(L, meta);
      lua_pushvalue(L, owner);
      lua_setiuservalue(L, -2, 1);
      lua_pushvalue(L, -1);
      lua_rawseti(L, -3, key);
    }
    return 1;
  }

  template<View view> int Get(lua_State* L) {
    jass::RequireWorld(L);
    const auto& unit = jass::CheckHandle(L, 1);
    if ((view == View::Queue && !classic::ProductionQueue::borrow(unit.value).ability) ||
        (view == View::Inventory && !classic::Inventory::borrow(unit.value).ability) ||
        (view == View::Hero && !classic::Hero::borrow(unit.value).ability) ||
        (view == View::Appearance && !classic::Appearance{classic::BorrowAgent(unit.value)}.sprite()) ||
        (view == View::Attack && !classic::Attack::borrow(unit.value)) ||
        (view == View::Movement && !classic::Movement::borrow(unit.value))) {
      lua_pushnil(L);
      return 1;
    }
    return Push(L, 1, view);
  }

  struct Receiver {
    View view;
    size_t handle;

    unsigned slot() const { return view == View::Second ? 1 : 0; }
    bool weapon() const { return view == View::First || view == View::Second; }

    classic::Movement movement(lua_State* L) const {
      auto m = classic::Movement::borrow(handle);
      if (!m) luaL_error(L, "movement component unavailable");
      return *m;
    }

    classic::Attack attack(lua_State* L) const {
      auto a = classic::Attack::borrow(handle);
      if (!a) luaL_error(L, "attack component unavailable");
      return *a;
    }
  };

  // Also leave the owner on top for .unit and child view creation.
  inline Receiver Check(lua_State* L) {
    jass::RequireWorld(L);
    const auto view = *static_cast<View*>(luaL_checkudata(L, 1, meta));
    lua_getiuservalue(L, 1, 1);
    const auto& unit = jass::HandleAt(L, -1);
    if (!jass::Valid(unit)) luaL_error(L, "stale agent handle for component");
    return {view, unit.value};
  }

  inline float Number(lua_State* L, int i, double low, double high) {
    luaL_checktype(L, i, LUA_TNUMBER);
    const auto n = lua_tonumber(L, i);
    if (!(n >= low && n <= high)) luaL_argerror(L, i, "number outside supported range");
    return static_cast<float>(n);
  }

  template<classic::DamageChannel channel> int AddDamage(lua_State* L) {
    luaL_checktype(L, 2, LUA_TNUMBER);
    const auto n = luaL_checkinteger(L, 2);
    constexpr int limit = channel == classic::DamageChannel::Dice ? 1000 : 1000000;
    if (n < -limit || n > limit) return luaL_argerror(L, 2, "damage delta out of range");
    const auto r = Check(L);
    if (!r.weapon() && r.view != View::Attack) return luaL_argerror(L, 1, "attack or weapon expected");
    const unsigned mask = r.weapon() ? 1u << r.slot() : 3;
    if (!r.attack(L).add(channel, mask, static_cast<int>(n)))
      return luaL_error(L, "invalid dice count or damage overflow");
    return 0;
  }

  inline int AddSpeed(lua_State* L) {
    const auto delta = Number(L, 2, -100, 100);
    const auto r = Check(L);
    if (r.view != View::Attack) return luaL_argerror(L, 1, "attack expected");
    r.attack(L).addSpeed(delta);
    return 0;
  }

  inline int AddMoveSpeed(lua_State* L) {
    const auto delta = Number(L, 2, -100, 100);
    const auto r = Check(L);
    if (r.view != View::Movement) return luaL_argerror(L, 1, "movement expected");
    r.movement(L).addSpeed(delta);
    return 0;
  }

  inline int AddArmor(lua_State* L) {
    const auto delta = Number(L, 2, -1000000, 1000000);
    const auto r = Check(L);
    if (r.view != View::Defense) return luaL_argerror(L, 1, "defense expected");
    classic::AddArmor(classic::BorrowAgent(r.handle), delta);
    return 0;
  }

  inline std::string_view Key(lua_State* L) {
    luaL_checktype(L, 2, LUA_TSTRING);
    size_t n;
    const auto* s = lua_tolstring(L, 2, &n);
    return {s, n};
  }

  inline classic::Appearance Appearance(lua_State* L, const Receiver& r) {
    classic::Appearance a{classic::BorrowAgent(r.handle)};
    if (!a.sprite()) luaL_error(L, "appearance unavailable");
    return a;
  }

  inline int Vector(lua_State* L, classic::Appearance::Vector v, bool rotation) {
    lua_createtable(L, 0, 3);
    unsigned i = 0;
    for (auto name : rotation ? std::array{"yaw", "pitch", "roll"} : std::array{"x", "y", "z"}) {
      lua_pushnumber(L, v[i++]);
      lua_setfield(L, -2, name);
    }
    return 1;
  }

  inline float Axis(lua_State* L, const char* key, float limit) {
    lua_pushstring(L, key);
    lua_rawget(L, 3);
    auto value = Number(L, -1, -limit, limit);
    lua_pop(L, 1);
    return value;
  }

  inline classic::Appearance Animation(lua_State* L) {
    const auto r = Check(L);
    if (r.view != View::Animation) luaL_argerror(L, 1, "animation expected");
    return Appearance(L, r);
  }

  inline int Sequences(lua_State* L) {
    auto a = Animation(L);
    lua_newtable(L);
    int next = 1;
    for (unsigned i = 0, n = a.count(); i < n; ++i) {
      auto seq = a.describe(i);
      if (!seq.name) continue;
      lua_createtable(L, 0, 3);
      lua_pushinteger(L, i);
      lua_setfield(L, -2, "index");
      lua_pushstring(L, seq.name);
      lua_setfield(L, -2, "name");
      lua_pushnumber(L, seq.milliseconds / 1000.);
      lua_setfield(L, -2, "duration");
      lua_rawseti(L, -2, next++);
    }
    return 1;
  }

  // Models spell numbered variants both "Attack - 1" and "Attack -1".
  // Prefer an exact sequence name; never let "Attack" pick "Attack Defend".
  inline bool SameName(std::string_view a, std::string_view b) {
    auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + 32 : int(c); };
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(),
        [&](char x, char y) { return lower(x) == lower(y); });
  }

  inline unsigned FindSequence(classic::Appearance a, std::string_view name, unsigned n) {
    unsigned match = n;
    if (name.empty()) return n;
    for (unsigned i = 0; i < n; ++i) {
      auto seq = a.describe(i);
      if (!seq.name) continue;
      std::string_view label(seq.name);
      if (SameName(name, label)) return i;
      if (match != n || !SameName(name, label.substr(0, name.size()))) continue;
      auto suffix = label.substr(name.size());
      if (!suffix.starts_with(" -")) continue;
      suffix.remove_prefix(2);
      while (suffix.starts_with(' ')) suffix.remove_prefix(1);
      if (!suffix.empty() && suffix.find_first_not_of("0123456789") == suffix.npos) match = i;
    }
    return match;
  }

  template<bool queue> int Play(lua_State* L) {
    const int args = lua_gettop(L);
    auto a = Animation(L);
    // Native playback allocates a queue entry before validating the index.
    unsigned n = a.count(), index = n;
    if (args >= 2 && lua_isinteger(L, 2)) {
      auto id = static_cast<lua_Unsigned>(lua_tointeger(L, 2));
      if (id < n) index = static_cast<unsigned>(id);
    } else if (args >= 2 && lua_type(L, 2) == LUA_TSTRING) {
      index = FindSequence(a, Key(L), n);
    } else return luaL_argerror(L, 2, "sequence index or name expected");
    bool valid = index < n && a.describe(index).name;
    if (valid) a.play(index, queue);
    lua_pushboolean(L, valid);
    return 1;
  }

  inline int ReadAnimation(lua_State* L, classic::Appearance a, std::string_view key) {
    if (key == "owner") return 1;
    if (key == "rate") lua_pushnumber(L, a.rate());
    else if (key == "effective_rate") lua_pushnumber(L, a.effectiveRate());
    else if (key == "sequences") lua_pushcfunction(L, Sequences);
    else if (key == "play") lua_pushcfunction(L, Play<false>);
    else if (key == "queue") lua_pushcfunction(L, Play<true>);
    else return luaL_error(L, "unknown animation member");
    return 1;
  }

  inline int Follow(lua_State* L) {
    const auto r = Check(L);
    if (r.view != View::Appearance) return luaL_argerror(L, 1, "appearance expected");
    lua_pushboolean(L, Appearance(L, r).follow());
    return 1;
  }

  inline const char* ModelPath(lua_State* L) {
    luaL_checktype(L, 3, LUA_TSTRING);
    size_t n;
    auto path = lua_tolstring(L, 3, &n);
    if (!n || n >= 260 || memchr(path, 0, n)) luaL_error(L, "invalid model path");
    return path;
  }

  inline int Target(lua_State* L) {
    auto target = classic::effectTarget(jass::CheckAgent(L, "effect"));
    if (!target) return lua_pushnil(L), 1;
    return jass::PushAgent(L, target, classic::attachmentKind(target));
  }

  inline int Reattach(lua_State* L) {
    lua_pushboolean(L, classic::reattach(jass::CheckAgent(L, "effect")));
    return 1;
  }

  template<bool create> int Attach(lua_State* L) {
    auto point = Key(L);
    classic::Attachment attachment;
    if (!attachment.parse(point)) return luaL_argerror(L, 2, "invalid attachment labels");
    auto path = create ? ModelPath(L) : nullptr;
    size_t host;
    if (luaL_testudata(L, 1, meta)) {
      auto r = Check(L);
      if (r.view != View::Appearance) return luaL_argerror(L, 1, "appearance expected");
      host = classic::BorrowAgent(r.handle);
    } else {
      host = jass::CheckAgent(L, "effect");
      if (classic::attachmentKind(host) != "effect") host = 0;
    }
    if constexpr (create) {
      auto handle = attachment.create(host, path);
      if (handle) jass::PushHandle(L, handle, "effect");
      else lua_pushnil(L);
    } else lua_pushboolean(L, attachment.available(host));
    return 1;
  }

  inline int ReadAppearance(lua_State* L, classic::Appearance a, std::string_view key) {
    if (key == "owner") return 1;
    if (key == "position") return Vector(L, a.position(), false);
    if (key == "rotation") return Vector(L, a.rotation(), true);
    if (key == "animation") return Push(L, -1, View::Animation);
    if (key == "attach") lua_pushcfunction(L, Attach<true>);
    else if (key == "has_attachment") lua_pushcfunction(L, Attach<false>);
    else if (key == "follow") lua_pushcfunction(L, Follow);
    else if (key == "model") lua_pushstring(L, a.model());
    else if (key == "scale") lua_pushnumber(L, a.scale());
    else if (key == "alpha" || key == "effective_alpha")
      lua_pushinteger(L, (key == "alpha" ? a.base() : a.effective()) >> 24);
    else if (key == "color" || key == "effective_color") {
      auto c = key == "color" ? a.base() : a.effective();
      lua_createtable(L, 0, 3);
      for (auto name : {"b", "g", "r"}) {
        lua_pushinteger(L, c & 255);
        lua_setfield(L, -2, name);
        c >>= 8;
      }
    } else return luaL_error(L, "unknown appearance member");
    return 1;
  }

  inline unsigned Channel(lua_State* L, int i) {
    if (!lua_isinteger(L, i) || static_cast<lua_Unsigned>(lua_tointeger(L, i)) > 255)
      luaL_error(L, "integer color channel in [0,255] expected");
    return static_cast<unsigned>(lua_tointeger(L, i));
  }

  inline int WriteAppearance(lua_State* L, const Receiver& r) {
    auto key = Key(L);
    if (key == "position" || key == "rotation") {
      luaL_checktype(L, 3, LUA_TTABLE);
      auto a = Appearance(L, r);
      bool ok = key == "position"
          ? a.position({Axis(L, "x", 65536), Axis(L, "y", 65536), Axis(L, "z", 65536)})
          : a.rotation({Axis(L, "yaw", 360), Axis(L, "pitch", 90), Axis(L, "roll", 360)});
      if (!ok) return luaL_error(L, "unsupported native transform controller");
    } else if (key == "model") {
      Appearance(L, r).model(ModelPath(L));
    } else if (key == "scale") {
      auto scale = Number(L, 3, 0.001, 100);
      Appearance(L, r).scale(scale);
    } else {
      unsigned value = 0, mask;
      if (key == "color") {
        luaL_checktype(L, 3, LUA_TTABLE);
        for (auto name : {"r", "g", "b"}) {
          lua_pushstring(L, name);
          lua_rawget(L, 3);
          value = (value << 8) | Channel(L, -1);
          lua_pop(L, 1);
        }
        mask = classic::Appearance::rgb;
      } else if (key == "alpha") {
        value = Channel(L, 3) << 24;
        mask = classic::Appearance::alpha;
      } else return luaL_error(L, "unknown or read-only appearance member");
      if (!Appearance(L, r).set(value, mask)) return luaL_error(L, "cannot persist item tint");
    }
    return 0;
  }

  constexpr int maxVitalPoints = 1 << 24; // Last consecutive integer in binary32.

  inline classic::Vital Vital(lua_State* L, const Receiver& r) {
    if (r.view != View::Life && r.view != View::Mana) luaL_argerror(L, 1, "vital expected");
    return {r.handle, r.view == View::Mana};
  }

  inline void RequireLiving(lua_State* L, classic::Vital v) {
    if (classic::UnitDead(v.handle)) luaL_error(L, "cannot modify a dead unit's vitals");
  }

  inline classic::Vital::Policy Policy(lua_State* L) {
    using P = classic::Vital::Policy;
    if (lua_isnoneornil(L, 3)) return P::Current;
    luaL_checktype(L, 3, LUA_TSTRING);
    size_t n;
    const char* s = lua_tolstring(L, 3, &n);
    std::string_view value(s, n);
    if (value == "current") return P::Current;
    if (value == "ratio") return P::Ratio;
    if (value == "delta") return P::Delta;
    luaL_argerror(L, 3, "expected current, ratio or delta");
    return P::Current;
  }

  inline int ChangeMax(lua_State* L, classic::Vital v, int arg, bool add, classic::Vital::Policy policy) {
    luaL_checktype(L, arg, LUA_TNUMBER);
    auto amount = luaL_checkinteger(L, arg);
    RequireLiving(L, v);
    const double old = v.maximum();
    const double value = static_cast<double>(amount);
    const double next = add ? old + value : value;
    if (!(next >= (v.mana ? 0 : 1) && next <= maxVitalPoints))
      return luaL_argerror(L, arg, "maximum outside supported range");
    if (next != old) v.addMax(static_cast<float>(next - old), policy);
    return 0;
  }

  template<bool add> int Maximum(lua_State* L) {
    auto policy = Policy(L);
    return ChangeMax(L, Vital(L, Check(L)), 2, add, policy);
  }

  inline int AddRegeneration(lua_State* L) {
    auto rate = Number(L, 2, 0, maxVitalPoints);
    auto duration = Number(L, 3, 0, 86400);
    if (rate <= 0 || duration <= 0) return luaL_error(L, "positive rate and duration expected");
    auto v = Vital(L, Check(L));
    RequireLiving(L, v);
    if (!v.addRegeneration(rate, duration)) return luaL_error(L, "cannot add regeneration");
    return 0;
  }

  inline int ReadVital(lua_State* L, classic::Vital v, std::string_view key) {
    if (key == "unit") return 1;
    if (key == "current") lua_pushnumber(L, v.current());
    else if (key == "max") lua_pushnumber(L, v.maximum());
    else if (key == "regeneration") {
      auto rate = v.regeneration();
      if (!rate) return luaL_error(L, "vital property unavailable");
      lua_pushnumber(L, *rate);
    } else if (key == "set_max") lua_pushcfunction(L, Maximum<false>);
    else if (key == "add_max") lua_pushcfunction(L, Maximum<true>);
    else if (key == "add_regeneration") lua_pushcfunction(L, AddRegeneration);
    else return luaL_error(L, "unknown vital member");
    return 1;
  }

  inline bool IsAttribute(View view) {
    return view == View::Strength || view == View::Agility || view == View::Intelligence;
  }

  inline classic::Hero Hero(lua_State* L, const Receiver& r) {
    if (r.view != View::Hero && !IsAttribute(r.view)) luaL_argerror(L, 1, "hero expected");
    auto h = classic::Hero::borrow(r.handle);
    if (!h.ability) luaL_error(L, "hero component unavailable");
    return h;
  }

  inline classic::Hero::Attribute Attribute(lua_State* L, const Receiver& r) {
    auto h = Hero(L, r);
    if (r.view == View::Strength) return h.strength();
    if (r.view == View::Agility) return h.agility();
    if (r.view != View::Intelligence) luaL_argerror(L, 1, "hero attribute expected");
    return h.intelligence();
  }

  inline int HeroInteger(lua_State* L, int index, int64_t lower, int64_t upper = INT_MAX) {
    luaL_checktype(L, index, LUA_TNUMBER);
    const auto n = luaL_checkinteger(L, index);
    if (n < INT_MIN || n > INT_MAX || n < lower || n > upper)
      luaL_argerror(L, index, "hero value outside supported range");
    return static_cast<int>(n);
  }

  inline void SetExperience(lua_State* L, classic::Hero h, int index, bool effects) {
    const auto xp = HeroInteger(L, index, 0);
    if (xp < h.experience()) luaL_argerror(L, index, "experience cannot decrease; lower hero.level instead");
    h.setExperience(xp, effects);
  }

  template<bool add> int ChangeBase(lua_State* L) {
    bool delta = true;
    if (!lua_isnoneornil(L, 3)) {
      luaL_checktype(L, 3, LUA_TSTRING);
      size_t n;
      const char* s = lua_tolstring(L, 3, &n);
      const std::string_view policy(s, n);
      if (policy == "ratio") delta = false;
      else if (policy != "delta") return luaL_argerror(L, 3, "expected delta or ratio");
    }
    const auto a = Attribute(L, Check(L));
    const int old = add ? a.value(false) : 0;
    const int amount = HeroInteger(L, 2, INT_MIN);
    const auto target = int64_t(old) + amount;
    if (target < 0 || target > INT_MAX) return luaL_argerror(L, 2, "invalid base attribute");
    a.set(static_cast<int>(target), delta);
    return 0;
  }

  enum class Progress { Level, Experience, Gain, Points };

  template<Progress op> int Advance(lua_State* L) {
    bool show = false;
    if (op != Progress::Points && !lua_isnoneornil(L, 3)) {
      luaL_checktype(L, 3, LUA_TBOOLEAN);
      show = lua_toboolean(L, 3);
    }
    const auto r = Check(L);
    if (r.view != View::Hero) return luaL_argerror(L, 1, "hero expected");
    const auto h = Hero(L, r);
    if constexpr (op == Progress::Level)
      h.setLevel(HeroInteger(L, 2, 1), show);
    else if constexpr (op == Progress::Experience)
      SetExperience(L, h, 2, show);
    else if constexpr (op == Progress::Gain)
      h.addExperience(HeroInteger(L, 2, 0, int64_t(INT_MAX) - h.experience()), show);
    else {
      const int64_t points = h.skillPoints();
      lua_pushboolean(L, h.addSkillPoints(HeroInteger(L, 2, -points, INT_MAX - points)));
      return 1;
    }
    return 0;
  }

  inline int ReadHero(lua_State* L, const Receiver& r, std::string_view key) {
    const auto h = Hero(L, r);
    if (key == "unit") return 1;
    if (key == "ability") return jass::PushAgent(L, h.ability, "ability");
    if (key == "strength") return Push(L, -1, View::Strength);
    if (key == "agility") return Push(L, -1, View::Agility);
    if (key == "intelligence") return Push(L, -1, View::Intelligence);
    if (key == "level") lua_pushinteger(L, h.level());
    else if (key == "experience") lua_pushinteger(L, h.experience());
    else if (key == "skill_points") lua_pushinteger(L, h.skillPoints());
    else if (key == "set_level") lua_pushcfunction(L, Advance<Progress::Level>);
    else if (key == "set_experience") lua_pushcfunction(L, Advance<Progress::Experience>);
    else if (key == "add_experience") lua_pushcfunction(L, Advance<Progress::Gain>);
    else if (key == "add_skill_points") lua_pushcfunction(L, Advance<Progress::Points>);
    else return luaL_error(L, "unknown hero member");
    return 1;
  }

  inline int ReadAttribute(lua_State* L, const Receiver& r, std::string_view key) {
    const auto a = Attribute(L, r);
    if (key == "unit") return 1;
    if (key == "base") lua_pushinteger(L, a.value(false));
    else if (key == "total") lua_pushinteger(L, a.value(true));
    else if (key == "bonus") lua_pushinteger(L, int64_t(a.value(true)) - a.value(false));
    else if (key == "growth") lua_pushnumber(L, a.growth);
    else if (key == "set_base") lua_pushcfunction(L, ChangeBase<false>);
    else if (key == "add_base") lua_pushcfunction(L, ChangeBase<true>);
    else return luaL_error(L, "unknown hero attribute member");
    return 1;
  }

  inline classic::Inventory Inventory(lua_State* L, const Receiver& r) {
    if (r.view != View::Inventory) luaL_argerror(L, 1, "inventory expected");
    auto inv = classic::Inventory::borrow(r.handle);
    if (!inv.ability) luaL_error(L, "inventory component unavailable");
    return inv;
  }

  inline int NextItem(lua_State* L) {
    const auto inv = Inventory(L, Check(L));
    auto pos = luaL_optinteger(L, 2, 0);
    if (pos < 0 || pos >= inv.capacity) return 0;
    for (int i = static_cast<int>(pos) + 1; i <= inv.capacity; ++i) {
      if (auto h = inv.item(i)) {
        lua_pushinteger(L, i);
        jass::PushHandle(L, h, "item");
        return 2;
      }
    }
    return 0;
  }

  inline int Items(lua_State* L) {
    Inventory(L, Check(L));
    lua_pushcfunction(L, NextItem);
    lua_pushvalue(L, 1);
    lua_pushinteger(L, 0);
    return 3;
  }

  inline int ReadInventory(lua_State* L, const Receiver& r) {
    auto inv = Inventory(L, r);
    if (lua_type(L, 2) == LUA_TNUMBER) {
      auto slot = luaL_checkinteger(L, 2);
      auto h = slot >= 1 && slot <= inv.capacity ? inv.item(static_cast<int>(slot)) : 0;
      if (h) jass::PushHandle(L, h, "item");
      else lua_pushnil(L);
      return 1;
    }
    const auto key = Key(L);
    if (key == "unit") return 1;
    if (key == "ability") return jass::PushAgent(L, inv.ability, "ability");
    if (key == "capacity") lua_pushinteger(L, inv.capacity);
    else if (key == "count") {
      int n = 0;
      for (int i = 1; i <= inv.capacity; ++i) if (inv.item(i)) ++n;
      lua_pushinteger(L, n);
    } else if (key == "items") lua_pushcfunction(L, Items);
    else return luaL_error(L, "unknown inventory member");
    return 1;
  }

  inline classic::ProductionQueue Queue(lua_State* L, const Receiver& r) {
    if (r.view != View::Queue) luaL_argerror(L, 1, "production queue expected");
    auto q = classic::ProductionQueue::borrow(r.handle);
    if (!q.ability) luaL_error(L, "production queue unavailable");
    return q;
  }

  inline int Cancel(lua_State* L) {
    const auto index = luaL_checkinteger(L, 2);
    const auto q = Queue(L, Check(L));
    lua_pushboolean(L, index >= 1 && index <= q.capacity && q.cancel(static_cast<unsigned>(index - 1)));
    return 1;
  }

  inline int ReadQueue(lua_State* L, const Receiver& r) {
    using Q = classic::ProductionQueue;
    const auto q = Queue(L, r);
    const auto key = Key(L);
    if (key == "unit") return 1;
    if (key == "capacity") lua_pushinteger(L, q.capacity);
    else if (key == "count") lua_pushinteger(L, q.count());
    else if (key == "cancel") lua_pushcfunction(L, Cancel);
    else if (key == "entries") {
      std::array<Q::Entry, Q::capacity> entries;
      const auto count = q.count();
      for (unsigned i = 0; i < count; ++i) entries[i] = q.entry(i);
      lua_createtable(L, count, 0);
      for (unsigned i = 0; i < count; ++i) {
        const auto& e = entries[i];
        lua_createtable(L, 0, 3);
        lua_pushlstring(L, objects::rawcode::fromEngine(e.id).data(), objects::rawcode::width);
        lua_setfield(L, -2, "type_id");
        const char* kind = "unknown";
        if (e.kind == Q::Kind::Train) kind = "train";
        else if (e.kind == Q::Kind::Research) {
          kind = "research";
          lua_pushinteger(L, e.level);
          lua_setfield(L, -2, "level");
        } else if (e.kind == Q::Kind::Revive) {
          if (auto hero = classic::resolveIdentity(e.hero)) {
            kind = "revive";
            jass::PushAgent(L, hero, "unit");
            lua_setfield(L, -2, "hero");
          }
        }
        lua_pushstring(L, kind);
        lua_setfield(L, -2, "kind");
        lua_rawseti(L, -2, i + 1);
      }
    } else if (key == "duration" || key == "remaining" || key == "progress") {
      const auto t = q.clock();
      if (key == "duration") lua_pushnumber(L, t.duration);
      else if (key == "remaining") lua_pushnumber(L, t.remaining);
      else lua_pushnumber(L, t.duration > 0 ? std::clamp(1.f - t.remaining / t.duration, 0.f, 1.f) : 0);
    } else return luaL_error(L, "unknown queue member");
    return 1;
  }

  inline int Index(lua_State* L) {
    const auto r = Check(L);
    if (r.view == View::Queue) return ReadQueue(L, r);
    if (r.view == View::Inventory) return ReadInventory(L, r);
    if (r.view == View::Hero) return ReadHero(L, r, Key(L));
    if (IsAttribute(r.view)) return ReadAttribute(L, r, Key(L));
    if (r.view == View::Life || r.view == View::Mana) return ReadVital(L, Vital(L, r), Key(L));
    if (r.view == View::Animation) return ReadAnimation(L, Appearance(L, r), Key(L));
    if (r.view == View::Appearance) return ReadAppearance(L, Appearance(L, r), Key(L));
    if (r.view == View::Weapons) {
      r.attack(L);
      luaL_checktype(L, 2, LUA_TNUMBER);
      const auto i = luaL_checkinteger(L, 2);
      if (i == 1 || i == 2) return Push(L, -1, i == 1 ? View::First : View::Second);
      lua_pushnil(L);
      return 1;
    }
    const auto key = Key(L);
    if (r.view == View::Movement) {
      const auto m = r.movement(L);
      if (key == "unit") return 1;
      if (key == "ability") return jass::PushAgent(L, m.ability(), "ability");
      if (key == "base_speed") lua_pushnumber(L, m.base());
      else if (key == "bonus_speed") lua_pushnumber(L, m.bonus());
      else if (key == "speed_multiplier") lua_pushnumber(L, m.multiplier());
      else if (key == "add_speed") lua_pushcfunction(L, AddMoveSpeed);
      else if (key == "speed")
        lua_pushnumber(L, CallFn<float>("GetUnitMoveSpeed", reinterpret_cast<HUnit>(r.handle)));
      else return luaL_error(L, "unknown movement member");
    } else if (r.view == View::Defense) {
      const auto d = classic::ReadDefense(classic::BorrowAgent(r.handle));
      if (key == "unit") return 1;
      if (key == "armor") lua_pushnumber(L, d.armor);
      else if (key == "armor_type") lua_pushstring(L, d.type);
      else if (key == "invulnerable") lua_pushboolean(L, d.invulnerable);
      else if (key == "add_armor") lua_pushcfunction(L, AddArmor);
      else return luaL_error(L, "unknown defense member");
    } else {
      const auto a = r.attack(L);
      if (key == "unit") return 1;
      if (key == "add_base_damage") lua_pushcfunction(L, AddDamage<classic::DamageChannel::Base>);
      else if (key == "add_bonus_damage") lua_pushcfunction(L, AddDamage<classic::DamageChannel::Bonus>);
      else if (key == "add_dice") lua_pushcfunction(L, AddDamage<classic::DamageChannel::Dice>);
      else if (r.view == View::Attack) {
        if (key == "ability") return jass::PushAgent(L, a.ability(), "ability");
        if (key == "weapons") return Push(L, -1, View::Weapons);
        if (key == "speed_multiplier") lua_pushnumber(L, a.speed());
        else if (key == "add_speed") lua_pushcfunction(L, AddSpeed);
        else return luaL_error(L, "unknown attack member");
      } else {
        const auto w = a.weapon(r.slot());
        if (key == "enabled") lua_pushboolean(L, w.enabled);
        else if (key == "base_damage") lua_pushinteger(L, w.base);
        else if (key == "bonus_damage") lua_pushinteger(L, w.bonus);
        else if (key == "dice") lua_pushinteger(L, w.dice);
        else if (key == "sides") lua_pushinteger(L, w.sides);
        else if (key == "base_min") lua_pushinteger(L, w.minimum());
        else if (key == "base_max") lua_pushinteger(L, w.maximum());
        else if (key == "min_damage") lua_pushinteger(L, w.minimum() + w.bonus);
        else if (key == "max_damage") lua_pushinteger(L, w.maximum() + w.bonus);
        else if (key == "cooldown") lua_pushnumber(L, w.cooldown);
        else if (key == "range") lua_pushnumber(L, w.range);
        else if (key == "interval") lua_pushnumber(L, a.interval(r.slot()));
        else return luaL_error(L, "unknown weapon member");
      }
    }
    return 1;
  }

  inline int Write(lua_State* L) {
    const auto r = Check(L);
    if (r.view == View::Queue) return luaL_error(L, "queue is read-only");
    if (r.view == View::Inventory) return luaL_error(L, "inventory is read-only");
    if (r.view == View::Hero) {
      const auto h = Hero(L, r);
      const auto key = Key(L);
      if (key == "level") h.setLevel(HeroInteger(L, 3, 1), false);
      else if (key == "experience") SetExperience(L, h, 3, false);
      else return luaL_error(L, "unknown or read-only hero member");
      return 0;
    }
    if (IsAttribute(r.view)) {
      if (Key(L) != "base") return luaL_error(L, "unknown or read-only hero attribute");
      Attribute(L, r).set(HeroInteger(L, 3, 0), true);
      return 0;
    }
    if (r.view == View::Life || r.view == View::Mana) {
      auto v = Vital(L, r);
      const auto key = Key(L);
      if (key == "max") return ChangeMax(L, v, 3, false, classic::Vital::Policy::Current);
      if (key != "current") return luaL_error(L, "unknown or read-only vital member");
      RequireLiving(L, v);
      v.current(Number(L, 3, 0, maxVitalPoints));
      return 0;
    }
    if (r.view == View::Animation) {
      if (Key(L) != "rate") return luaL_error(L, "unknown or read-only animation member");
      Appearance(L, r).rate(r.handle, Number(L, 3, 0, 100));
      return 0;
    }
    if (r.view == View::Appearance) return WriteAppearance(L, r);
    if (r.view == View::Movement) {
      if (Key(L) != "base_speed") return luaL_error(L, "unknown or read-only movement member");
      const auto speed = Number(L, 3, 0, 100000);
      r.movement(L);
      CallFn<void>("SetUnitMoveSpeed", reinterpret_cast<HUnit>(r.handle), speed);
      return 0;
    }
    if (!r.weapon()) return luaL_error(L, "read-only component");
    const auto key = Key(L);
    const auto a = r.attack(L);
    if (key == "cooldown") a.setCooldown(r.slot(), Number(L, 3, 0.1, 3600));
    else if (key == "range") a.setRange(r.slot(), Number(L, 3, 0, 100000));
    else return luaL_error(L, "unknown or read-only weapon member");
    return 0;
  }

  inline int Length(lua_State* L) {
    const auto r = Check(L);
    if (r.view != View::Weapons) return luaL_error(L, "weapon list expected");
    r.attack(L);
    lua_pushinteger(L, 2);
    return 1;
  }
}
