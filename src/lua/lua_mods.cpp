#include "pch.h"
#include "engine/classic/adapter.h"
#include "engine/classic/jass/handles.h"
#include "lua/lua_mods.h"
#include "lua/package_api.h"
#include "lua/object_data.h"
#include "engine/classic/objects/objects.h"
#include "engine/classic/objects/assets.h"
#include "engine/classic/jass/call.h"
#include "lua/jass.h"
#include "engine/classic/selection.h"
#include "engine/classic/weapon.h"
#include <deque>
#include <memory>
#include <set>

namespace {

  // Each instance belongs to one mod in one world. No Lua references cross reset.
  struct Vm {
    lua_State* L = luaL_newstate();
    std::string id;
    std::map<std::string, int, std::less<>> fields;
    ModState* current{};
    bool creating{}, inAction{}, failed{};
    struct SessionTimer { double seconds; double next; int ref; };
    std::vector<SessionTimer> sessionTimers;
    HObject sessionClock{};
    double simulationTime = -1.0;

    struct Completion {
      classic::Receipt receipt;
      int callback, value;
    };
    std::deque<Completion> completions;

    struct PlayerRef { HObject handle{}; };

    explicit Vm(std::string name) : id(std::move(name)) {}
    ~Vm() { if (L) lua_close(L); }

    void Log(const char* message) const {
      SessionTrace(message);
      OutputDebugStringA(std::format("Lua [{}] {}\n", id, message).c_str());
    }
    static Vm& Self(lua_State* l) { return **static_cast<Vm**>(lua_getextraspace(l)); }

    static ModState& State(lua_State* l) {
      if (!Self(l).current) luaL_error(l, "no active game context");
      return *Self(l).current;
    }
    static int Field(lua_State* l) {
      auto& keys = Self(l).fields;
      size_t n;
      const char* key = luaL_checklstring(l, 2, &n);
      auto it = keys.find(std::string_view(key, n));
      if (it == keys.end()) return luaL_error(l, "undeclared field '%s'", key);
      return it->second;
    }
    static int Read(lua_State* l) {
      lua_pushinteger(l, State(l).Get(Field(l)));
      return 1;
    }
    static int Write(lua_State* l) {
      const auto value = luaL_checkinteger(l, 3);
      if (value < INT32_MIN || value > INT32_MAX) return luaL_error(l, "expected signed 32-bit value");
      State(l).Set(Field(l), static_cast<int>(value));
      return 0;
    }

    static int Subscribe(lua_State* l) {
      if (!Self(l).creating) return luaL_error(l, "install triggers in on_create only");
      const bool timer = lua_toboolean(l, lua_upvalueindex(1));
      const double interval = timer ? luaL_checknumber(l, 1) : 0;
      if (timer && !(interval >= 0.01 && interval <= 86400))
        return luaL_error(l, "timer interval outside 0.01..86400 seconds");
      size_t n;
      const char* key = luaL_checklstring(l, timer ? 2 : 1, &n);
      auto code = State(l).Action(std::string_view(key, n));
      if (!code) return luaL_error(l, "unknown action '%s'", key);
      auto t = CallFn<HTrigger>("CreateTrigger");
      if (t && CallFn<HTriggerAction>("TriggerAddAction", t, code)) {
        auto event = timer
          ? CallFn<HEvent>("TriggerRegisterTimerEvent", t, static_cast<float>(interval), true)
          : CallFn<HEvent>("TriggerRegisterGameEvent", t, CallFn<HObject>("ConvertGameEvent", 256));
        if (event) return 0;
      }
      if (t) CallFn<void>("DestroyTrigger", t);
      return luaL_error(l, "trigger registration failed");
    }

    static int ExecCount(lua_State* l) {
      if (!Self(l).inAction) return luaL_error(l, "trigger_count requires an action");
      auto t = CallFn<HTrigger>("GetTriggeringTrigger");
      lua_pushinteger(l, CallFn<int>("GetTriggerExecCount", t));
      return 1;
    }

    static int Player(lua_State* l) {
      if (Self(l).ending) return luaL_error(l, "world has ended");
      const auto id = luaL_checkinteger(l, 1);
      if (id < 0 || id > 15) return luaL_error(l, "player id outside 0..15");
      auto player = CallFn<HObject>("Player", static_cast<int>(id));
      if (!player) return luaL_error(l, "Player returned a null handle");
      auto* out = static_cast<PlayerRef*>(lua_newuserdatauv(l, sizeof(PlayerRef), 0));
      out->handle = player;
      luaL_getmetatable(l, "shw3.player");
      lua_setmetatable(l, -2);
      return 1;
    }

    static PlayerRef& CheckPlayer(lua_State* l) {
      if (Self(l).ending) luaL_error(l, "world has ended");
      return *static_cast<PlayerRef*>(luaL_checkudata(l, 1, "shw3.player"));
    }
    static int PlayerId(lua_State* l) {
      lua_pushinteger(l, CallFn<int>("GetPlayerId", CheckPlayer(l).handle));
      return 1;
    }
    static int PlayerGold(lua_State* l) {
      lua_pushinteger(l, CallFn<int>("GetPlayerState", CheckPlayer(l).handle, 1));
      return 1;
    }
    static int PlayerUnits(lua_State* l) {
      lua_pushinteger(l, CallFn<int>("GetPlayerUnitCount", CheckPlayer(l).handle, true));
      return 1;
    }

    static int SessionEvery(lua_State* l) {
      auto& vm = Self(l);
      const double seconds = luaL_checknumber(l, 1);
      if (!(seconds >= 0.01 && seconds <= 86400))
        return luaL_error(l, "session timer interval outside 0.01..86400 seconds");
      luaL_checktype(l, 2, LUA_TFUNCTION);
      lua_pushvalue(l, 2);
      const int ref = luaL_ref(l, LUA_REGISTRYINDEX);
      vm.sessionTimers.push_back({seconds, -1.0, ref});
      return 0;
    }

    static int SessionTime(lua_State* l) {
      const auto value = Self(l).simulationTime;
      if (value < 0.0) return luaL_error(l, "simulation time is not available yet");
      lua_pushnumber(l, value);
      return 1;
    }

    static classic::Selection Selection(lua_State* l, classic::SelectionQuery query) {
      classic::Selection selected;
      if (!classic::ReadSelection(selected, query)) luaL_error(l, "selection unavailable");
      return selected;
    }

    static int SelectionCount(lua_State* l) {
      lua_pushinteger(l, Selection(l, classic::SelectionQuery::Count).count);
      return 1;
    }

    static int SelectionContains(lua_State* l) {
      const auto u = Unit(l);
      const auto selected = Selection(l, classic::SelectionQuery::Units);
      for (unsigned i = 0; i < selected.count; ++i) {
        if (selected.units[i] == u) {
          lua_pushboolean(l, true);
          return 1;
        }
      }
      lua_pushboolean(l, false);
      return 1;
    }

    static int Primary(lua_State* l) {
      const auto selected = Selection(l, classic::SelectionQuery::Primary);
      if (selected.primary) jass::PushHandle(l, reinterpret_cast<size_t>(selected.primary), "unit");
      else lua_pushnil(l);
      return 1;
    }

    static int SelectedUnits(lua_State* l) {
      const auto selected = Selection(l, classic::SelectionQuery::Units);
      PushUnits(l, selected, 0, selected.count);
      return 1;
    }

    static void PushUnits(lua_State* l, const classic::Selection& selected, unsigned begin, unsigned end) {
      lua_createtable(l, end - begin, 0);
      for (unsigned i = begin; i < end; ++i) {
        jass::PushHandle(l, reinterpret_cast<size_t>(selected.units[i]), "unit");
        lua_rawseti(l, -2, i - begin + 1);
      }
    }

    static int Subgroup(lua_State* l) {
      const auto s = Selection(l, classic::SelectionQuery::Subgroups);
      if (!s.active) lua_newtable(l);
      else PushUnits(l, s, s.active == 1 ? 0 : s.ends[s.active - 2], s.ends[s.active - 1]);
      return 1;
    }

    static int Subgroups(lua_State* l) {
      const auto s = Selection(l, classic::SelectionQuery::Subgroups);
      lua_createtable(l, s.groups, 0);
      for (unsigned i = 0; i < s.groups; ++i) {
        PushUnits(l, s, i ? s.ends[i - 1] : 0, s.ends[i]);
        lua_rawseti(l, -2, i + 1);
      }
      if (s.active) lua_pushinteger(l, s.active);
      else lua_pushnil(l);
      return 2;
    }

    static HUnit Unit(lua_State* l) {
      auto* h = static_cast<jass::Handle*>(luaL_checkudata(l, 1, jass::handleMeta));
      if (h->type != "unit") luaL_argerror(l, 1, "unit expected");
      return reinterpret_cast<HUnit>(h->value);
    }

    static int Weapon(lua_State* l) {
      auto stats = weapon::Primary(Unit(l));
      if (!stats) {
        lua_pushnil(l);
        return 1;
      }
      lua_createtable(l, 0, 6);
      if (stats->modifiers) {
        lua_pushinteger(l, stats->modifiers->bonusDamage);
        lua_setfield(l, -2, "bonus_damage");
        lua_pushnumber(l, stats->modifiers->speed);
        lua_setfield(l, -2, "attack_speed_multiplier");
      }
      lua_pushinteger(l, stats->base);
      lua_setfield(l, -2, "base_damage");
      lua_pushinteger(l, stats->diceCount);
      lua_setfield(l, -2, "dice");
      lua_pushinteger(l, stats->dieSides);
      lua_setfield(l, -2, "sides");
      lua_pushnumber(l, stats->seconds);
      lua_setfield(l, -2, "cooldown");
      return 1;
    }

    static int SetDamage(lua_State* l) {
      const auto n = luaL_checkinteger(l, 2);
      if (lua_type(l, 2) != LUA_TNUMBER || n < 0 || n > 1000000)
        return luaL_argerror(l, 2, "expected base damage in [0, 1000000]");
      if (!weapon::SetDamage(Unit(l), static_cast<int>(n))) return luaL_error(l, "weapon unavailable");
      return 0;
    }

    static int SetCooldown(lua_State* l) {
      const auto n = luaL_checknumber(l, 2);
      if (lua_type(l, 2) != LUA_TNUMBER || !(n >= 0.1 && n <= 3600))
        return luaL_argerror(l, 2, "expected seconds in [0.1, 3600]");
      if (!weapon::SetCooldown(Unit(l), static_cast<float>(n))) return luaL_error(l, "weapon unavailable");
      return 0;
    }

    static int RawCode(lua_State* l) {
      auto& state = State(l);
      HCode code{};
      if (lua_isfunction(l, 1)) {
        lua_pushvalue(l, 1);
        int ref = luaL_ref(l, LUA_REGISTRYINDEX);
        code = state.Anonymous([vm = &Self(l), ref](ModState& s) { vm->Call(ref, Action, &s); });
        if (!code) {
          luaL_unref(l, LUA_REGISTRYINDEX, ref);
          return luaL_error(l, "cannot create callback");
        }
      } else {
        size_t len;
        const auto* key = luaL_checklstring(l, 1, &len);
        code = state.Action({key, len});
        if (!code) return luaL_error(l, "unknown action '%s'", key);
      }
      auto* out = static_cast<size_t*>(lua_newuserdatauv(l, sizeof(size_t), 0));
      *out = reinterpret_cast<size_t>(code);
      luaL_setmetatable(l, jass::codeMeta);
      return 1;
    }

    bool ending{};
    template<lua_CFunction fn> static int Raw(lua_State* l) {
      if (Self(l).ending) return luaL_error(l, "world has ended");
      return fn(l);
    }

    bool Protected(int results, int nargs = 0) {
      const auto outer = lua_gethook(L);
      lua_sethook(L, [](lua_State* l, lua_Debug*) { luaL_error(l, "instruction limit"); },
                  LUA_MASKCOUNT, 200000);
      const auto status = lua_pcall(L, nargs, results, 0);
      lua_sethook(L, outer, outer ? LUA_MASKCOUNT : 0, outer ? 200000 : 0);
      if (status == LUA_OK) return true;
      failed = true;
      const char* error = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : nullptr;
      Log(error ? error : "script error");
      lua_pop(L, 1);
      return false;
    }

    enum Phase { Create, Restore, Frame, Action, End };
    void Call(int ref, Phase phase, ModState* state) {
      if (failed) return;
      auto* previous = current;
      const auto wasCreating = creating, wasAction = inAction;
      ending = phase == End;
      current = state;
      creating = phase == Create;
      inAction = phase == Action;
      lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
      Protected(0);
      current = previous;
      creating = wasCreating;
      inAction = wasAction;
    }

    template<bool write> static int Objects(lua_State* l) {
      auto& vm = Self(l);
      if (vm.ending || (write && !vm.current))
        return luaL_error(l, "object edit requires an active handler");
      luaL_checktype(l, 1, LUA_TFUNCTION);
      bool notify = write && !lua_isnoneornil(l, 2);
      if (notify) luaL_checktype(l, 2, LUA_TFUNCTION);
      int top = lua_gettop(l);
      {
        classic::Receipt receipt;
        if (classic::accessObjects(write, [&](const objects::Source& source, objects::Database& draft) {
              return objects::access(l, source, draft, write);
            }, receipt)) {
          if (notify) {
            lua_pushvalue(l, 2);
            int callback = luaL_ref(l, LUA_REGISTRYINDEX);
            lua_pushvalue(l, -1);
            vm.completions.push_back({std::move(receipt), callback, luaL_ref(l, LUA_REGISTRYINDEX)});
          }
          return 1;
        }
      }
      if (lua_gettop(l) == top) return luaL_error(l, "object database unavailable or busy");
      return lua_error(l);
    }

    void Deliver(ModState& state) {
      // A completion can enqueue another edit. Its receipt stays pending
      // until the next frame, even if it belongs to this very same VM.
      while (!failed && !completions.empty() && completions.front().receipt->has_value()) {
        auto item = std::move(completions.front());
        completions.pop_front();
        auto result = item.receipt->value();
        lua_rawgeti(L, LUA_REGISTRYINDEX, item.callback);
        lua_pushstring(L, result == classic::Publication::Applied ? "applied" :
                          result == classic::Publication::Rejected ? "rejected" : "fault");
        if (item.value == LUA_REFNIL) lua_pushnil(L);
        else lua_rawgeti(L, LUA_REGISTRYINDEX, item.value);
        luaL_unref(L, LUA_REGISTRYINDEX, item.callback);
        luaL_unref(L, LUA_REGISTRYINDEX, item.value);
        current = &state;
        Protected(0, 2);
        current = nullptr;
      }
    }

    void SessionFrame(ModState* state) {
      if (failed) return;
      if (!sessionClock) {
        sessionClock = CallFn<HObject>("CreateTimer");
        if (!sessionClock) {
          failed = true;
          Log("could not create simulation clock");
          return;
        }
        CallFn<void>("TimerStart", sessionClock, 1000000.0f, false, HCode{});
      }
      simulationTime = CallFn<float>("TimerGetElapsed", sessionClock);
      current = state;
      // A nested native callback may append another timer.
      for (size_t i = 0, n = sessionTimers.size(); i < n; ++i) {
        auto& timer = sessionTimers[i];
        if (timer.next < 0.0) timer.next = simulationTime + timer.seconds;
        if (simulationTime < timer.next) continue;
        do { timer.next += timer.seconds; } while (timer.next <= simulationTime);
        lua_rawgeti(L, LUA_REGISTRYINDEX, timer.ref);
        Protected(0);
        if (failed) break;
      }
      current = nullptr;
    }

    void ClearSessionTimers() {
      for (const auto& timer : sessionTimers) luaL_unref(L, LUA_REGISTRYINDEX, timer.ref);
      sessionTimers.clear();
    }

    bool Load(const packages::Package& package) {
      const auto& source = package.main;
      if (!L) return false;
      *static_cast<Vm**>(lua_getextraspace(L)) = this;
      luaL_requiref(L, "_G", luaopen_base, 1);
      lua_pop(L, 1);
      for (auto name : {"dofile", "loadfile", "load", "pcall", "xpcall", "collectgarbage",
                        "rawset", "getmetatable", "setmetatable", "print", "warn"}) {
        lua_pushnil(L);
        lua_setglobal(L, name);
      }
      for (const luaL_Reg lib : {luaL_Reg{"math", luaopen_math}, {"string", luaopen_string},
                                 {"table", luaopen_table}, {"utf8", luaopen_utf8}}) {
        luaL_requiref(L, lib.name, lib.func, 1);
        lua_pop(L, 1);
      }
      // Keep state distinct from ordinary tables, including module descriptors.
      lua_newuserdatauv(L, 1, 0);
      lua_newtable(L);
      lua_pushcfunction(L, Read);
      lua_setfield(L, -2, "__index");
      lua_pushcfunction(L, Write);
      lua_setfield(L, -2, "__newindex");
      lua_setmetatable(L, -2);
      lua_setglobal(L, "state");

      lua_newtable(L);
      lua_pushcfunction(L, [](lua_State* l) { Self(l).Log(luaL_checkstring(l, 1)); return 0; });
      lua_setfield(L, -2, "log");
      lua_pushcfunction(L, ExecCount);
      lua_setfield(L, -2, "trigger_count");
      for (bool timer : {false, true}) {
        lua_pushboolean(L, timer);
        lua_pushcclosure(L, Subscribe, 1);
        lua_setfield(L, -2, timer ? "every" : "on_loaded");
      }
      lua_setglobal(L, "game");
      luaL_newmetatable(L, "shw3.player");
      lua_newtable(L);
      lua_pushcfunction(L, PlayerId); lua_setfield(L, -2, "id");
      lua_pushcfunction(L, PlayerGold); lua_setfield(L, -2, "gold");
      lua_pushcfunction(L, PlayerUnits); lua_setfield(L, -2, "unit_count");
      lua_setfield(L, -2, "__index");
      lua_pop(L, 1);
      luaL_newmetatable(L, jass::handleMeta);
      lua_pushcfunction(L, jass::Equal);
      lua_setfield(L, -2, "__eq");
      lua_pop(L, 1);
      luaL_newmetatable(L, jass::codeMeta);
      lua_pop(L, 1);
      lua_newtable(L);
      lua_pushcfunction(L, Raw<jass::Call>);
      lua_setfield(L, -2, "call");
      lua_pushcfunction(L, Raw<jass::Signature>);
      lua_setfield(L, -2, "signature");
      lua_pushcfunction(L, RawCode);
      lua_setfield(L, -2, "code");
      lua_setglobal(L, "jass");
      lua_newtable(L);
      lua_pushcfunction(L, Raw<Primary>); lua_setfield(L, -2, "primary");
      lua_pushcfunction(L, Raw<Subgroup>); lua_setfield(L, -2, "subgroup");
      lua_pushcfunction(L, Raw<Subgroups>); lua_setfield(L, -2, "subgroups");
      lua_pushcfunction(L, Raw<SelectedUnits>); lua_setfield(L, -2, "units");
      lua_pushcfunction(L, Raw<SelectionCount>); lua_setfield(L, -2, "count");
      lua_pushcfunction(L, Raw<SelectionContains>); lua_setfield(L, -2, "contains");
      lua_setglobal(L, "selection");
      lua_newtable(L);
      lua_pushcfunction(L, Raw<SetDamage>);
      lua_setfield(L, -2, "set_weapon1_base_damage");
      lua_pushcfunction(L, Raw<SetCooldown>);
      lua_setfield(L, -2, "set_weapon1_cooldown");
      lua_pushcfunction(L, Raw<Weapon>);
      lua_setfield(L, -2, "weapon1");
      lua_setglobal(L, "war3");
      packages::install(L, classic::sessionPlan(), package, "main.lua");
      if (luaL_loadbufferx(L, source.data(), source.size(), ("@" + id + ".lua").c_str(), "t") != LUA_OK) {
        Log(lua_tostring(L, -1));
        return false;
      }
      if (!Protected(1)) return false;
      if (lua_istable(L, -1)) return true;
      if (!lua_isfunction(L, -1)) return false;

      // A factory is still ordinary Lua. It is called exactly once while the
      // session descriptor is being built and receives only early-safe APIs.
      lua_newtable(L);
      lua_newtable(L);
      lua_pushcfunction(L, Player); lua_setfield(L, -2, "player");
      lua_setfield(L, -2, "game");
      lua_newtable(L);
      lua_pushcfunction(L, SessionEvery); lua_setfield(L, -2, "every");
      lua_pushcfunction(L, SessionTime); lua_setfield(L, -2, "time");
      lua_setfield(L, -2, "session");
      lua_newtable(L);
      lua_pushcfunction(L, Objects<false>); lua_setfield(L, -2, "read");
      lua_pushcfunction(L, Objects<true>); lua_setfield(L, -2, "edit");
      lua_setfield(L, -2, "objects");
      return Protected(1, 1) && lua_istable(L, -1);
    }
  };

  bool Describe(const std::shared_ptr<Vm>& vm, ModSpec& spec) {
    auto* L = vm->L;
    spec.id = vm->id;
    lua_getfield(L, 1, "schema");
    if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) <= 0 || lua_tointeger(L, -1) > INT32_MAX) return false;
    spec.schema = static_cast<int>(lua_tointeger(L, -1));
    lua_pop(L, 1);

    std::set<int> used;
    for (auto group : {"fields", "actions"}) {
      lua_getfield(L, 1, group);
      if (!lua_isnil(L, -1)) {
        if (!lua_istable(L, -1)) return false;
        lua_pushnil(L);
        while (lua_next(L, 2)) {
          if (lua_type(L, -2) != LUA_TSTRING) return false;
          std::string name(lua_tostring(L, -2), static_cast<size_t>(lua_rawlen(L, -2)));
          if (std::string_view(group) == "fields") {
            const auto value = lua_tointeger(L, -1);
            if (!lua_isinteger(L, -1) || value < 1 || value > INT32_MAX ||
                !used.insert(static_cast<int>(value)).second) return false;
            vm->fields.emplace(name, static_cast<int>(value));
            lua_pop(L, 1);
          } else {
            if (!lua_isfunction(L, -1)) return false;
            int ref = luaL_ref(L, LUA_REGISTRYINDEX);
            spec.actions.emplace(name, [vm, ref](ModState& s) { vm->Call(ref, Vm::Action, &s); });
          }
        }
      }
      lua_pop(L, 1);
    }
    auto bind = [&](const char* key, Vm::Phase phase, ModHandler& target) {
      lua_getfield(L, 1, key);
      if (lua_isfunction(L, -1)) {
        int ref = luaL_ref(L, LUA_REGISTRYINDEX);
        target = [vm, phase, ref](ModState& s) { vm->Call(ref, phase, &s); };
      } else {
        if (!lua_isnil(L, -1)) return false;
        lua_pop(L, 1);
      }
      return true;
    };
    if (!bind("on_create", Vm::Create, spec.onCreate) ||
        !bind("on_restore", Vm::Restore, spec.onRestore) ||
        !bind("on_frame", Vm::Frame, spec.onFrame)) return false;
    // Factories and actions can register timers without an on_frame handler.
    auto frame = std::move(spec.onFrame);
    spec.onFrame = [vm, frame = std::move(frame)](ModState& state) {
      vm->Deliver(state);
      if (frame) frame(state);
      if (frame || !vm->sessionTimers.empty()) vm->SessionFrame(&state);
    };

    lua_getfield(L, 1, "on_end");
    if (!lua_isnil(L, -1) && !lua_isfunction(L, -1)) return false;
    int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    spec.onEnd = [vm, ref] { if (ref != LUA_REFNIL) vm->Call(ref, Vm::End, nullptr); };
    lua_settop(L, 0);
    return true;
  }
}

std::vector<ModSpec> DiscoverLuaMods() {
  std::vector<ModSpec> mods;
  std::set<std::string> failed;
  for (auto& package : classic::sessionPlan()) {
    if (std::any_of(package.imports.begin(), package.imports.end(),
                    [&](auto& name) { return failed.contains(name); })) {
      failed.insert(package.id);
      OutputDebugStringA(("SHW3 skipped dependent " + package.id + "\n").c_str());
      continue;
    }
    if (package.main.empty())
      continue;
    auto vm = std::make_shared<Vm>(package.id);
    ModSpec spec{};
    if (!vm->Load(package) || !Describe(vm, spec)) {
      failed.insert(package.id);
      vm->Log("package Session rejected");
      continue;
    }
    mods.push_back(std::move(spec));
  }
  return mods;
}
