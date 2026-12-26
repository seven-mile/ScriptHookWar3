#pragma once
#include "engine/classic/combat.h"
#include "engine/classic/appearance.h"
#include "engine/classic/movement.h"
#include "lua/ability.h"

namespace components {
  // A widget caches its views by logical slot, never by native address.
  enum class View { Appearance, Movement, Defense, Attack, Weapons, First, Second };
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
    if ((view == View::Appearance && !classic::Appearance{classic::BorrowAgent(unit.value)}.sprite()) ||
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

  inline int ReadAppearance(lua_State* L, classic::Appearance a, std::string_view key) {
    if (key == "owner") return 1;
    if (key == "model") lua_pushstring(L, a.model());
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
    if (key == "model") {
      luaL_checktype(L, 3, LUA_TSTRING);
      size_t n;
      auto path = lua_tolstring(L, 3, &n);
      if (!n || n >= 260 || memchr(path, 0, n)) return luaL_error(L, "invalid model path");
      Appearance(L, r).model(path);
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

  inline int Index(lua_State* L) {
    const auto r = Check(L);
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
      if (key == "ability") return abilities::Push(L, m.ability());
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
        if (key == "ability") return abilities::Push(L, a.ability());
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
