#include "../../pch.h"

#include "../func_call.h"
#include "JassPlayer.h"

JassPlayer::JassPlayer(int player_id)
    : JassHandle(CallFn<HPlayer>("Player", player_id)) {}

JassPlayer JassPlayer::EnumPlayer() { return CallFn<HPlayer>("GetEnumPlayer"); }

JassPlayer JassPlayer::FilterPlayer() {
  return CallFn<HPlayer>("GetFilterPlayer");
}

JassPlayer JassPlayer::TriggerPlayer() {
  return CallFn<HPlayer>("GetTriggerPlayer");
}

JassPlayer JassPlayer::LocalPlayer() {
  return CallFn<HPlayer>("GetLocalPlayer");
}

JassPlayer JassPlayer::NeutralPassive() {
  return CallFn<HPlayer>("Player", PLAYER_ID::NEUTRAL_PASSIVE);
}

JassPlayer JassPlayer::NeutralAggressive() {
  return CallFn<HPlayer>("Player", PLAYER_ID::NEUTRAL_AGGRESSIVE);
}

const JassPlayer &JassPlayer::SetTechResearchLevel(int techCode,
                                                   int level) const {
  CallFn<void>("SetPlayerTechResearched", handle, techCode, level);
  return *this;
}

bool JassPlayer::GetTechResearchState(int techCode) const {
  return CallFn<bool>("GetPlayerTechResearched", handle, techCode, true);
}

int JassPlayer::GetTechResearchLevel(int techCode) const {
  return CallFn<int>("GetPlayerTechCount", handle, techCode, true);
}

std::string JassPlayer::GetName() const {
  return CallFn<const char *>("GetPlayerName", handle);
}

const JassPlayer &JassPlayer::SetName(std::string const &name) const {
  CallFn<void>("SetPlayerName", handle, name.c_str());
  return *this;
}

PLAYER_COLOR JassPlayer::GetColor() const {
  return CallFn<PLAYER_COLOR>("GetPlayerColor", handle);
}

const JassPlayer &JassPlayer::SetColor(PLAYER_COLOR const &color) const {
  CallFn<void>("SetPlayerColor", handle, color);
  return *this;
}

int JassPlayer::GetState(PLAYER_STATE const &state) const {
  return CallFn<int>("GetPlayerState", handle, state);
}

const JassPlayer &JassPlayer::SetState(PLAYER_STATE const &state,
                                       int value) const {
  CallFn<void>("SetPlayerState", handle, state, value);
  return *this;
}

float JassPlayer::GetHandicapHP() const {
  return CallFn<float>("GetPlayerHandicap", handle);
}

const JassPlayer &JassPlayer::SetHandicapHP(float handicap_hp) const {
  CallFn<void>("SetPlayerHandicap", handle, handicap_hp);
  return *this;
}

float JassPlayer::GetHandicapXP() const {
  return CallFn<float>("GetPlayerHandicapXP", handle);
}

const JassPlayer &JassPlayer::SetHandicapXP(float handicap_xp) const {
  CallFn<void>("SetPlayerHandicapXP", handle, handicap_xp);
  return *this;
}

RACE JassPlayer::GetRace() const {
  return CallFn<RACE>("GetPlayerRace", handle);
}

int JassPlayer::GetTeam() const { return CallFn<int>("GetPlayerTeam", handle); }

PLAYER_SLOT_STATE JassPlayer::GetSlotState() const {
  return CallFn<PLAYER_SLOT_STATE>("GetPlayerSlotState", handle);
}

MAP_CONTROL JassPlayer::GetController() const {
  return CallFn<MAP_CONTROL>("GetPlayerController", handle);
}

JassUnitGroup JassPlayer::GetAllUnits() const {
  auto grp = CallFn<HGroup>("CreateGroup");
  CallFn<void>("GroupEnumUnitsOfPlayer", grp, handle, 0);
  return grp;
}

JassUnitGroup JassPlayer::GetSelectedUnits() const {
  auto grp = CallFn<HGroup>("CreateGroup");
  CallFn<void>("GroupEnumUnitsSelected", grp, handle, 0);
  return grp;
}

bool JassPlayer::IsAllyWith(JassPlayer otherPlayer) const {
  return CallFn<bool>("IsPlayerAlly", handle, otherPlayer.handle);
}

bool JassPlayer::IsEnemyWith(JassPlayer otherPlayer) const {
  return CallFn<bool>("IsPlayerEnemy", handle, otherPlayer.handle);
}

bool JassPlayer::IsObserver() const {
  return CallFn<bool>("IsPlayerObserver", handle);
}

bool JassPlayer::IsPointVisible(float x, float y) const {
  return CallFn<bool>("IsVisibleToPlayer", x, y, handle);
}

bool JassPlayer::IsPointFogged(float x, float y) const {
  return CallFn<bool>("IsFoggedToPlayer", x, y, handle);
}

bool JassPlayer::IsPointMasked(float x, float y) const {
  return CallFn<bool>("IsMaskedToPlayer", x, y, handle);
}

bool JassPlayer::GetAlliance(JassPlayer otherPlayer, ALLIANCE_TYPE type) const {
  return CallFn<bool>("GetPlayerAlliance", handle, otherPlayer.handle, type);
}

JassPlayer const& JassPlayer::SetAlliance(JassPlayer otherPlayer, ALLIANCE_TYPE type,
                                    bool value) const {
  CallFn<void>("SetPlayerAlliance", handle, otherPlayer.handle, type, value);
  return *this;
}

JassPlayer const& JassPlayer::SetAllianceAllyBJ(JassPlayer otherPlayer,
                                          bool value) const {
  SetAlliance(otherPlayer, ALLIANCE_TYPE::PASSIVE, value);
  SetAlliance(otherPlayer, ALLIANCE_TYPE::HELP_REQUEST, value);
  SetAlliance(otherPlayer, ALLIANCE_TYPE::HELP_RESPONSE, value);
  SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_XP, value);
  SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_SPELLS, value);
  return *this;
}

JassPlayer const& JassPlayer::SetAllianceBJ(JassPlayer otherPlayer,
                                      ALLIANCE_TYPE_BJ type) const {
  switch (type) {
  case ALLIANCE_TYPE_BJ::UNALLIED:
    SetAllianceAllyBJ(otherPlayer, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_VISION, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_CONTROL, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_ADVANCED_CONTROL, false);
    break;
  case ALLIANCE_TYPE_BJ::UNALLIED_VISION:
    SetAllianceAllyBJ(otherPlayer, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_VISION, true);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_CONTROL, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_ADVANCED_CONTROL, false);
    break;
  case ALLIANCE_TYPE_BJ::ALLIED:
    SetAllianceAllyBJ(otherPlayer, true);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_VISION, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_CONTROL, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_ADVANCED_CONTROL, false);
    break;
  case ALLIANCE_TYPE_BJ::ALLIED_VISION:
    SetAllianceAllyBJ(otherPlayer, true);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_VISION, true);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_CONTROL, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_ADVANCED_CONTROL, false);
    break;
  case ALLIANCE_TYPE_BJ::ALLIED_UNITS:
    SetAllianceAllyBJ(otherPlayer, true);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_VISION, true);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_CONTROL, true);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_ADVANCED_CONTROL, false);
    break;
  case ALLIANCE_TYPE_BJ::ALLIED_ADVUNITS:
    SetAllianceAllyBJ(otherPlayer, true);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_VISION, true);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_CONTROL, true);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_ADVANCED_CONTROL, true);
    break;
  case ALLIANCE_TYPE_BJ::NEUTRAL:
    SetAllianceAllyBJ(otherPlayer, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_VISION, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_CONTROL, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_ADVANCED_CONTROL, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::PASSIVE, true);
    break;
  case ALLIANCE_TYPE_BJ::NEUTRAL_VISION:
    SetAllianceAllyBJ(otherPlayer, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_VISION, true);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_CONTROL, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::SHARED_ADVANCED_CONTROL, false);
    SetAlliance(otherPlayer, ALLIANCE_TYPE::PASSIVE, true);
    break;
  default:
    MessageBoxA(NULL, "Unreachable", "ScriptHookWar3", MB_ICONERROR);
    abort();
    break;
  }
  return *this;
}

const JassPlayer &JassPlayer::DisplayText(std::string const &text,
                                          float duration, float x,
                                          float y) const {
  if (fabs(duration) < 1e-7) {
    CallFn<void>("DisplayTextToPlayer", handle, x, y, text.c_str());
  } else {
    CallFn<void>("DisplayTimedTextToPlayer", handle, x, y, duration,
                 text.c_str());
  }
  return *this;
}
