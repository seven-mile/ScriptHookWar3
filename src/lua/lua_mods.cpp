#include "pch.h"
#include <span>
#include "lua/evaluate.h"
#include "engine/classic/adapter.h"
#include "engine/classic/jass/handles.h"
#include "lua/lua_mods.h"
#include "lua/package_api.h"
#include "lua/object_data.h"
#include "engine/classic/objects/objects.h"
#include "engine/classic/objects/assets.h"
#include "engine/classic/jass/call.h"
#include "lua/jass.h"
#include "lua/script.h"
#include "engine/classic/jass/vm.h"
#include "runtime/mod_session.h"
#include "engine/classic/selection.h"
#include "lua/components.h"
#include "lua/unit.h"
#include "lua/upgrade.h"
#include "lua/ui_binding.h"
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

    explicit Vm(std::string name) : id(std::move(name)) {}
    ~Vm() { if (L) lua_close(L); }

    void Log(const char* message) const {
      SessionTrace(message);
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
      jass::PushHandle(l, reinterpret_cast<size_t>(player), "player");
      return 1;
    }

    static HPlayer CheckPlayer(lua_State* l) {
      if (Self(l).ending) luaL_error(l, "world has ended");
      const auto& h = jass::CheckHandle(l, 1);
      if (h.type != "player") luaL_argerror(l, 1, "player expected");
      return reinterpret_cast<HPlayer>(h.value);
    }
    static int PlayerId(lua_State* l) {
      lua_pushinteger(l, CallFn<int>("GetPlayerId", CheckPlayer(l)));
      return 1;
    }
    static int PlayerGold(lua_State* l) {
      lua_pushinteger(l, CallFn<int>("GetPlayerState", CheckPlayer(l), 1));
      return 1;
    }
    static int PlayerUnits(lua_State* l) {
      lua_pushinteger(l, CallFn<int>("GetPlayerUnitCount", CheckPlayer(l), true));
      return 1;
    }

    static int Kind(lua_State* l) {
      const auto name = jass::HandleAt(l, 1).type;
      lua_pushlstring(l, name.data(), name.size());
      return 1;
    }

    static int IsA(lua_State* l) {
      const auto& h = jass::HandleAt(l, 1);
      luaL_checktype(l, 2, LUA_TSTRING);
      size_t n;
      const auto* type = luaL_checklstring(l, 2, &n);
      lua_pushboolean(l, jass::Accepts({type, n}, h.type));
      return 1;
    }

    static int IsValid(lua_State* l) {
      const auto& h = jass::HandleAt(l, 1);
      if (!h.identity) return luaL_argerror(l, 1, "agent expected");
      lua_pushboolean(l, !Self(l).ending && jass::Valid(h));
      return 1;
    }

    static int Life(lua_State* l) {
      State(l);
      const auto& h = jass::CheckHandle(l, 1);
      lua_pushnumber(l, CallFn<float>("GetWidgetLife", reinterpret_cast<HWidget>(h.value)));
      return 1;
    }

    static int ItemTypeId(lua_State* l) {
      State(l);
      const auto& h = jass::CheckHandle(l, 1);
      const auto id = objects::rawcode::fromEngine(CallFn<int>("GetItemTypeId", h.value));
      lua_pushlstring(l, id.data(), objects::rawcode::width);
      return 1;
    }

    static int HandleIndex(lua_State* l) {
      const auto& h = jass::HandleAt(l, 1);
      size_t n;
      const auto* name = luaL_checklstring(l, 2, &n);
      const std::string_view key{name, n};
      struct Member {
        std::string_view type, name;
        lua_CFunction function;
        bool method;
      };
      // Shared VM and Agent operations, including native-backed convenience methods.
      static constexpr Member sessionMembers[] = {
        {"handle", "kind", Kind, false},
        {"handle", "is_a", IsA, true},
        {"agent", "is_valid", IsValid, true},
        {"player", "id", PlayerId, true},
        {"player", "gold", PlayerGold, true},
        {"player", "unit_count", PlayerUnits, true},
        {"widget", "current_life", Life, false},
      };
      // These require the independently verified component layouts and operations.
      static constexpr Member instanceMembers[] = {
        {"player", "upgrades", upgrades::Collection, false},
        {"unit", "queue", components::Get<components::View::Queue>, false},
        {"unit", "inventory", components::Get<components::View::Inventory>, false},
        {"item", "add_grant", objects::addGrant, true},
        {"item", "grants", equipment::Grants, false},
        {"item", "carrier", equipment::Carrier<false>, false},
        {"item", "slot", equipment::Carrier<true>, false},
        {"item", "charges", equipment::Charges, false},
        {"ability", "grant", equipment::Source<true>, false},
        {"ability", "item", equipment::Source<false>, false},
        {"item", "type_id", ItemTypeId, false},
        {"unit", "type_id", units::TypeId, false},
        {"unit", "change_type", units::ChangeType, true},
        {"unit", "add_ability", abilities::Add, true},
        {"effect", "target", components::Target, false},
        {"effect", "reattach", components::Reattach, true},
        {"effect", "attach", components::Attach<true>, true},
        {"effect", "has_attachment", components::Attach<false>, true},
        {"ability", "remove", abilities::Modify<abilities::Edit::Remove>, true},
        {"ability", "level", abilities::GetStat<abilities::Stat::Level>, false},
        {"ability", "definition", objects::abilityDefinition, false},
        {"ability", "mana_cost", abilities::GetStat<abilities::Stat::Mana>, false},
        {"ability", "cooldown", abilities::GetStat<abilities::Stat::Duration>, false},
        {"ability", "cooldown_remaining", abilities::GetStat<abilities::Stat::Remaining>, false},
        {"ability", "set_level", abilities::Apply<abilities::Operation::Level>, true},
        {"ability", "start_cooldown", abilities::Apply<abilities::Operation::Start>, true},
        {"ability", "end_cooldown", abilities::Apply<abilities::Operation::End>, true},
        {"ability", "permanence_count", abilities::Permanence, false},
        {"ability", "add_permanence", abilities::Modify<abilities::Edit::AddPermanence>, true},
        {"ability", "remove_permanence", abilities::Modify<abilities::Edit::RemovePermanence>, true},
        {"unit", "ability", abilities::List<abilities::Query::First>, true},
        {"unit", "abilities", abilities::List<abilities::Query::All>, true},
        {"unit", "abilities_of_class", abilities::List<abilities::Query::Class>, true},
        {"ability", "type_id", abilities::Code<false>, false},
        {"ability", "class", abilities::Code<true>, false},
        {"ability", "disabled", abilities::Read<abilities::Field::Disabled>, false},
        {"ability", "hidden", abilities::Read<abilities::Field::Hidden>, false},
        {"ability", "disable_count", abilities::Read<abilities::Field::DisableCount>, false},
        {"ability", "hide_count", abilities::Read<abilities::Field::HideCount>, false},
        {"ability", "disable", abilities::Change<true>, true},
        {"ability", "enable", abilities::Change<false>, true},
        {"ability", "hide", abilities::Visibility<true>, true},
        {"ability", "show", abilities::Visibility<false>, true},
        {"ability", "unit", abilities::Unit, false},
        {"ability", "is_attached", abilities::Attached, true},
        {"unit", "appearance", components::Get<components::View::Appearance>, false},
        {"item", "appearance", components::Get<components::View::Appearance>, false},
        {"unit", "dead", units::Dead, false},
        {"unit", "hero", components::Get<components::View::Hero>, false},
        {"unit", "life", components::Get<components::View::Life>, false},
        {"unit", "mana", components::Get<components::View::Mana>, false},
        {"unit", "movement", components::Get<components::View::Movement>, false},
        {"unit", "attack", components::Get<components::View::Attack>, false},
        {"unit", "defense", components::Get<components::View::Defense>, false},
      };
      auto lookup = [&](std::span<const Member> list) -> const Member* {
        for (const auto& m : list) {
          if (key == m.name && jass::Accepts(m.type, h.type)) return &m;
        }
        return nullptr;
      };
      auto m = lookup(sessionMembers);
      if (!m && SessionSupport().instances) m = lookup(instanceMembers);
      if (m) {
        if (!m->method) return m->function(l);
        lua_pushcfunction(l, m->function);
        return 1;
      }
      return luaL_error(l, "unknown handle member '%s'", name);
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

    static void PushFocus(lua_State* l, const classic::Selection& s) {
      if (s.primary) jass::PushHandle(l, reinterpret_cast<size_t>(s.primary), "unit");
      else if (s.item) jass::PushHandle(l, reinterpret_cast<size_t>(s.item), "item");
      else lua_pushnil(l);
    }

    static int Focus(lua_State* l) {
      PushFocus(l, Selection(l, classic::SelectionQuery::Focus));
      return 1;
    }

    static void PushUnits(lua_State* l, const classic::Selection::Units& units, unsigned begin, unsigned end) {
      lua_createtable(l, end - begin, 0);
      for (unsigned i = begin; i < end; ++i) {
        jass::PushHandle(l, reinterpret_cast<size_t>(units[i]), "unit");
        lua_rawseti(l, -2, i - begin + 1);
      }
    }

    static int SelectedUnits(lua_State* l) {
      const auto s = Selection(l, classic::SelectionQuery::Units);
      PushUnits(l, s.units, 0, s.count);
      return 1;
    }

    static int Subgroup(lua_State* l) {
      const auto s = Selection(l, classic::SelectionQuery::Snapshot);
      if (!s.active) lua_newtable(l);
      else PushUnits(l, s.grouped, s.active == 1 ? 0 : s.ends[s.active - 2], s.ends[s.active - 1]);
      return 1;
    }

    static int Snapshot(lua_State* l) {
      const auto s = Selection(l, classic::SelectionQuery::Snapshot);
      lua_createtable(l, 0, 4);
      PushFocus(l, s);
      lua_setfield(l, -2, "focus");
      PushUnits(l, s.units, 0, s.count);
      lua_setfield(l, -2, "units");
      lua_createtable(l, s.groups, 0);
      for (unsigned i = 0; i < s.groups; ++i) {
        PushUnits(l, s.grouped, i ? s.ends[i - 1] : 0, s.ends[i]);
        lua_rawseti(l, -2, i + 1);
      }
      lua_setfield(l, -2, "subgroups");
      if (s.active) {
        lua_pushinteger(l, s.active);
        lua_setfield(l, -2, "active");
      }
      return 1;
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

    [[nodiscard]] bool Protected(int results, int nargs = 0) {
      const auto outer = lua_gethook(L);
      const auto mask = lua_gethookmask(L), count = lua_gethookcount(L);
      lua_sethook(L, [](lua_State* l, lua_Debug*) { luaL_error(l, "instruction limit"); },
                  LUA_MASKCOUNT, 200000);
      const auto status = lua_pcall(L, nargs, results, 0);
      lua_sethook(L, outer, mask, count);
      if (status == LUA_OK) return true;
      const char* error = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : nullptr;
      Log(error ? error : "script error");
      lua_pop(L, 1);
      return false;
    }

    enum Phase { Create, Restore, Frame, UI, Action, End };
    bool uiFailed{}, canEvaluate{};
    void Call(int ref, Phase phase, ModState* state) {
      if (failed || (phase == UI && uiFailed)) return;
      auto* previous = current;
      const bool previousEval = canEvaluate;
      canEvaluate = phase == Frame;
      const auto wasCreating = creating, wasAction = inAction;
      ending = phase == End;
      current = state;
      creating = phase == Create;
      inAction = phase == Action;
      lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
      auto outer = ui::lua::active;
      ui::lua::active = phase == UI ? ui::lua::Dispatch{L, id.c_str()} : ui::lua::Dispatch{};
      if (!Protected(0)) {
        if (phase == UI) {
          uiFailed = true;
          Log(("on_ui disabled for " + id).c_str());
        } else {
          failed = true;
        }
      }
      ui::lua::active = outer;
      current = previous;
      canEvaluate = previousEval;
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
        if (!Protected(0, 2)) failed = true;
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
        if (!Protected(0)) failed = true;
        if (failed) break;
      }
      current = nullptr;
    }

    void ClearSessionTimers() {
      for (const auto& timer : sessionTimers) luaL_unref(L, LUA_REGISTRYINDEX, timer.ref);
      sessionTimers.clear();
    }

    static int Evaluate(lua_State* l) {
      auto& vm = Self(l);
      if (!vm.canEvaluate) return luaL_error(l, "ctx.evaluate requires on_frame");
      vm.canEvaluate = false;
      const int results = lua_eval::evaluate(l);
      vm.canEvaluate = true;
      return results;
    }

    bool Load(const packages::Package& package) {
      const auto& source = package.main;
      if (!L) return false;
      if (!classic::AgentBindingsMatch()) {
        Log("agent resolver does not match the registered native");
        return false;
      }
      *static_cast<Vm**>(lua_getextraspace(L)) = this;
      lua_newtable(L);
      lua_setfield(L, LUA_REGISTRYINDEX, jass::handles);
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
      if (SessionSupport().ui) {
        lua_newtable(L);
        lua_pushcfunction(L, ui::lua::window); lua_setfield(L, -2, "window");
        lua_pushcfunction(L, ui::lua::id); lua_setfield(L, -2, "id");
        lua_pushcfunction(L, ui::lua::text); lua_setfield(L, -2, "text");
        lua_pushcfunction(L, ui::lua::same_line); lua_setfield(L, -2, "same_line");
        lua_pushcfunction(L, ui::lua::separator); lua_setfield(L, -2, "separator");
        lua_pushcfunction(L, ui::lua::drag_int); lua_setfield(L, -2, "drag_int");
        lua_pushcfunction(L, ui::lua::drag_float); lua_setfield(L, -2, "drag_float");
        lua_pushcfunction(L, ui::lua::button); lua_setfield(L, -2, "button");
        lua_pushcfunction(L, ui::lua::checkbox); lua_setfield(L, -2, "checkbox");
        lua_pushcfunction(L, ui::lua::input_text); lua_setfield(L, -2, "input_text");
        lua_pushcfunction(L, ui::lua::shortcut); lua_setfield(L, -2, "shortcut");
        lua_pushcfunction(L, ui::lua::modal); lua_setfield(L, -2, "modal");
        lua_pushcfunction(L, ui::lua::display_size); lua_setfield(L, -2, "display_size");
        lua_pushcfunction(L, ui::lua::child); lua_setfield(L, -2, "child");
        lua_pushcfunction(L, ui::lua::scroll_to_bottom); lua_setfield(L, -2, "scroll_to_bottom");
        lua_setglobal(L, "ui");
      }
      luaL_newmetatable(L, equipment::meta);
      lua_pushcfunction(L, equipment::ReadGrant);
      lua_setfield(L, -2, "__index");
      lua_pop(L, 1);
      luaL_newmetatable(L, components::meta);
      lua_pushcfunction(L, components::Write);
      lua_setfield(L, -2, "__newindex");
      lua_pushcfunction(L, components::Length);
      lua_setfield(L, -2, "__len");
      lua_pushcfunction(L, components::Index);
      lua_setfield(L, -2, "__index");
      lua_pop(L, 1);
      luaL_newmetatable(L, jass::handleMeta);
      lua_pushcfunction(L, HandleIndex);
      lua_setfield(L, -2, "__index");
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
      script::PushVM(L);
      lua_setfield(L, -2, "vm");
      lua_setglobal(L, "jass");
      if (SessionSupport().selection) {
        lua_newtable(L);
        lua_pushcfunction(L, Raw<Focus>); lua_setfield(L, -2, "focus");
        lua_pushcfunction(L, Raw<Subgroup>); lua_setfield(L, -2, "subgroup");
        lua_pushcfunction(L, Raw<Snapshot>); lua_setfield(L, -2, "snapshot");
        lua_pushcfunction(L, Raw<SelectedUnits>); lua_setfield(L, -2, "units");
        lua_setglobal(L, "selection");
      }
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
      if (SessionSupport().objects) {
        lua_newtable(L);
        lua_pushcfunction(L, Objects<false>); lua_setfield(L, -2, "read");
        lua_pushcfunction(L, Objects<true>); lua_setfield(L, -2, "edit");
        lua_setfield(L, -2, "objects");
      }
      lua_pushcfunction(L, Evaluate); lua_setfield(L, -2, "evaluate");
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
        !bind("on_ui", Vm::UI, spec.onUI) ||
        !bind("on_frame", Vm::Frame, spec.onFrame)) return false;
    // Factories and actions can register timers without an on_frame handler.
    auto frame = std::move(spec.onFrame);
    spec.onFrame = [vm, frame = std::move(frame), hasUI = bool(spec.onUI)](ModState& state) {
      vm->Deliver(state);
      if (frame) frame(state);
      if (frame || hasUI || !vm->sessionTimers.empty()) vm->SessionFrame(&state);
    };

    lua_getfield(L, 1, "on_end");
    if (!lua_isnil(L, -1) && !lua_isfunction(L, -1)) return false;
    int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    spec.onEnd = [vm, ref] { if (ref != LUA_REFNIL) vm->Call(ref, Vm::End, nullptr); };
    lua_settop(L, 0);
    return true;
  }
}

void jass::RequireWorld(lua_State* L) {
  Vm::State(L);
}

std::vector<ModSpec> DiscoverSessionMods() {
  std::vector<ModSpec> mods;
  std::set<std::string> failed;
  const auto features = SessionSupport();
  auto included = classic::takeCompiledScripts();
  for (auto& package : classic::sessionPlan()) {
    if (std::any_of(package.imports.begin(), package.imports.end(),
                    [&](auto& name) { return failed.contains(name); })) {
      failed.insert(package.id);
      OutputDebugStringA(("SHW3 skipped dependent " + package.id + "\n").c_str());
      continue;
    }
    const bool needsData = !package.assets.empty() ||
        std::ranges::any_of(package.scripts, [](const auto& script) { return !script.empty(); });
    if ((!features.objects && needsData) || (!features.scripts && !package.compile.empty())) {
      failed.insert(package.id);
      SessionTrace(("skipped package requiring map loading: " + package.id).c_str());
      continue;
    }
    if (package.main.empty() && package.compile.empty()) continue;
    auto script = included.find(package.id);
    // Restores can bypass compilation. A same-named map function alone
    // must never arm an initializer or its companion Lua session.
    if (!package.compile.empty() && script == included.end()) {
      if (!mods::HasSavedModule(package.id)) {
        failed.insert(package.id);
        SessionTrace(("JASS unavailable " + package.id + ": no active compilation or saved module").c_str());
        continue;
      }
      SessionTrace(("JASS restored " + package.id).c_str());
    }
    if (script != included.end() && !script->second.empty()) {
      auto functions = classic::scriptFunctions();
      auto signature = functions ? functions->signature(script->second) : std::nullopt;
      if (!signature || signature->count || std::string_view(signature->returns) != "nothing") {
        failed.insert(package.id);
        SessionTrace(("invalid JASS initializer " + package.id + ": " + script->second).c_str());
        continue;
      }
    }
    if (script != included.end()) SessionTrace(("JASS compiled " + package.id).c_str());
    ModSpec spec{package.id, 1};
    if (!package.main.empty()) {
      auto vm = std::make_shared<Vm>(package.id);
      if (!vm->Load(package) || !Describe(vm, spec) || (spec.onUI && !features.ui)) {
        failed.insert(package.id);
        vm->Log("package Session rejected");
        continue;
      }
    }
    if (script != included.end() && !script->second.empty()) {
      // Share the package's existing saved marker. Restored Sessions never
      // repeat trigger installation, even for a package with no Lua entry.
      spec.onCreate = [init = script->second, create = std::move(spec.onCreate)](ModState& state) {
        CallFn<int>("ExecuteFunc", init);
        if (create) create(state);
      };
    }
    mods.push_back(std::move(spec));
  }
  return mods;
}
