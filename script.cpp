#include "pch.h"

#include "war3/jass_string.h"
#include "war3/hash_table.h"
#include "war3/native_table.h"
#include "war3/func_callback.h"
#include "war3/func_call.h"
#include "war3/jass_helper.h"
#include "war3/game_end_event.h"

#include "war3/wrapper/JassPlayer.h"
#include "war3/wrapper/JassHero.h"
#include "war3/wrapper/JassTrigger.h"
#include "war3/wrapper/ScriptMenu.h"
#include "war3/wrapper/JassContext.h"

#include "keyboard_manager.h"

#include <format>

void ScriptInit(void) {
  // F5 -> display menu
  static ScriptMenu* pMainMenu{ nullptr }, * pResMenu{ nullptr },
    * pUnitMenu{ nullptr }, * pUnit2Menu{ nullptr },
    * pPlayersMenu{ nullptr };
  static std::vector<ScriptMenu*> pPlayerMenus;
  static bool init = false;

  auto initMenus = [](){
    pMainMenu = new ScriptMenu{};
    pResMenu = new ScriptMenu{};
    pUnitMenu = new ScriptMenu{};
    pUnit2Menu = new ScriptMenu{};
    pPlayersMenu = new ScriptMenu{};
    ScriptMenu &mainMenu = *pMainMenu,
               &resMenu = *pResMenu,
               &unitMenu = *pUnitMenu,
               &unit2Menu = *pUnit2Menu,
               &playersMenu = *pPlayersMenu;

    mainMenu.AddSubMenuButton("资源", resMenu);
    mainMenu.AddSubMenuButton("单位特殊性", unitMenu);
    mainMenu.AddSubMenuButton("玩家管理", playersMenu);
    mainMenu.AddActionButton("退出", []() {});

    { // map Visiblity
      auto fogMod = CallFn<HFogModifier>(
        "CreateFogModifierRect",
        JassPlayer::LocalPlayer().handle,
        FOG_STATE::VISIBLE,
        JCtx::GetWorldBounds(),
        true,
        false
        );

      resMenu.AddSwitchButton("关闭地图", "打开地图", [=]() {
        CallFn<void>("FogModifierStop", fogMod);
        resMenu.Display();
      }, [=]() {
        CallFn<void>("FogModifierStart", fogMod);
        resMenu.Display();
      });
    }
    resMenu.AddActionButton("加100000钱", [=]() {
      auto ply = JassPlayer::LocalPlayer();
      ply.SetState(PLAYER_STATE::RESOURCE_GOLD,
        ply.GetState(PLAYER_STATE::RESOURCE_GOLD) + 100000);
      resMenu.Display();
    });
    resMenu.AddActionButton("加100000木", [=]() {
      auto ply = JassPlayer::LocalPlayer();
      ply.SetState(PLAYER_STATE::RESOURCE_LUMBER,
        ply.GetState(PLAYER_STATE::RESOURCE_LUMBER) + 100000);
      resMenu.Display();
    });
    resMenu.AddActionButton("清人口到30", [=]() {
      auto ply = JassPlayer::LocalPlayer();
      ply.SetState(PLAYER_STATE::RESOURCE_FOOD_CAP, 100)
        .SetState(PLAYER_STATE::RESOURCE_FOOD_USED, 30);
      resMenu.Display();
    });

    { // fast train
      auto trgTrain = JassTrigger::CreateForPlayerUnitsEvent(JassPlayer::LocalPlayer(), EVENT_PLAYER_UNIT::TRAIN_START);
      trgTrain.SetIsEnabled(false).AddAction([]() {
        auto trainer = JassUnit::TriggerUnit();
        auto trainee = JassUnit::Create(
          JassPlayer::LocalPlayer(),
          JCtx::GetTrainedUnitType(),
          trainer.GetRallyPoint(),
          0.0
        );
        CallFn<void>("SetUnitUseFood", trainee.handle, false);
        // cancel current training
        trainer.IssueOrder(ORDER_ID::cancel);
      });
      auto trgRsch = JassTrigger::CreateForPlayerUnitsEvent(JassPlayer::LocalPlayer(), EVENT_PLAYER_UNIT::RESEARCH_START);
      trgRsch.SetIsEnabled(false).AddAction([](){
        auto rsch = JCtx::GetResearched();

        JassPlayer::LocalPlayer().SetTechResearchLevel(
          rsch, JassPlayer::LocalPlayer().GetTechResearchLevel(rsch) + 1);
        JassUnit::TriggerUnit().IssueOrder(ORDER_ID::cancel);
      });
      resMenu.AddSwitchButton("取消快速训练单位", "快速训练单位",
        [=]() { trgTrain.SetIsEnabled(false); trgRsch.SetIsEnabled(false); resMenu.Display(); },
        [=]() { trgTrain.SetIsEnabled(true);  trgRsch.SetIsEnabled(true);  resMenu.Display(); });
    }

    { // left arrow key to fast construction / upgrade
      JassTrigger::CreateForPlayerEvent(JassPlayer::LocalPlayer(), EVENT_PLAYER::ARROW_LEFT_DOWN)
        .AddAction([]() {
        JassPlayer::LocalPlayer().GetSelectedUnits().FirstUnit()
          .SetConstructionProgress(100)
          .SetUpgradeProgress(100);
      });
    }

    resMenu.AddSubMenuButton("返回", mainMenu);
    resMenu.AddActionButton("退出", []() {});

    { // auto full unit state
      auto trgLife = JassTrigger::CreateForPlayerUnitsEvent(
        JassPlayer::LocalPlayer(), EVENT_PLAYER_UNIT::ATTACKED);
      trgLife.SetIsEnabled(false).AddAction([]() {
        auto unit = JassUnit::TriggerUnit();
        unit.SetState(UNIT_STATE::LIFE, unit.GetState(UNIT_STATE::MAX_LIFE));
      });
      auto trgMana = JassTrigger::CreateForPlayerUnitsEvent(
        JassPlayer::LocalPlayer(), EVENT_PLAYER_UNIT::SPELL_ENDCAST);
      trgMana.SetIsEnabled(false).AddAction([]() {
        auto unit = JassUnit::TriggerUnit();
        unit.SetState(UNIT_STATE::MANA, unit.GetState(UNIT_STATE::MAX_MANA))
          .ResetCooldown();
      });
      unitMenu.AddSwitchButton("取消全部己方单位无敌", "全部己方单位无敌",
        [=]() {
        trgLife.SetIsEnabled(false);
        trgMana.SetIsEnabled(false);
        unitMenu.Display();
      },
        [=]() {
        trgLife.SetIsEnabled(true);
        trgMana.SetIsEnabled(true);
        unitMenu.Display();
      });
    }

    { // patrol & smart to teleport
      auto trg = JassTrigger::CreateForPlayerUnitsEvent(JassPlayer::LocalPlayer(), EVENT_PLAYER_UNIT::ISSUED_POINT_ORDER);
      trg.SetIsEnabled(false).AddAction([]() {
        if (JCtx::GetIssuedOrderId() == ORDER_ID::patrol
          || JCtx::GetIssuedOrderId() == ORDER_ID::smart
              && KeyboardManager::IsKeyDown(VK_UP)
              && KeyboardManager::IsKeyDown(VK_DOWN)) {
          auto unit = JCtx::GetOrderedUnit();
          auto point = JCtx::GetOrderPoint();
          unit.SetPosition(point.x, point.y);
        }
      });

      unitMenu.AddSwitchButton("关闭P闪", "开启P闪",
        [=]() { trg.SetIsEnabled(false); unitMenu.Display(); },
        [=]() { trg.SetIsEnabled(true);  unitMenu.Display(); });
    }

    unitMenu.AddSubMenuButton("下一页", unit2Menu);

    unitMenu.AddSubMenuButton("返回主菜单", mainMenu);
    unitMenu.AddActionButton("退出", []() {});

    unit2Menu.AddActionButton("控制所选单位", [=]() {
      auto ply = JassPlayer::LocalPlayer();
      ply.GetSelectedUnits()
        .ForEach([=](JassUnit unit) { unit.SetOwner(ply); unit2Menu.Display(); });
    });

    unit2Menu.AddActionButton("复制所选单位", [=]() {
      auto ply = JassPlayer::LocalPlayer();
      ply.GetSelectedUnits().ForEach([=](JassUnit unit) {
        auto new_unit = JassUnit::Create(
          ply, unit.GetTypeId(), unit.GetX(), unit.GetY(), unit.GetFacing());
        if (new_unit.IsType(UNIT_TYPE::HERO)) {
          auto orig_hero = JassHero(unit), new_hero = JassHero(new_unit);
          // silently copy all hero data
          new_hero.SetXP(orig_hero.GetXP(), false);
          new_hero.SetStrength(orig_hero.GetStrength());
          new_hero.SetAgility(orig_hero.GetAgility());
          new_hero.SetIntelligence(orig_hero.GetIntelligence());
        }
      });
      unit2Menu.Display();
    });

    unit2Menu.AddActionButton("杀死所选单位", [=]() {
      auto ply = JassPlayer::LocalPlayer();
      ply.GetSelectedUnits()
        .ForEach([=](JassUnit unit) { unit.Kill(); unit2Menu.Display(); });
    });

    unit2Menu.AddActionButton("设置最高移动速度", [=]() {
      auto ply = JassPlayer::LocalPlayer();
      ply.GetSelectedUnits()
        .ForEach([=](JassUnit unit) { unit.SetMoveSpeed(1000); unit2Menu.Display(); });
    });

    unit2Menu.AddActionButton("增加所选英雄无敌三围", [=]() {
      JassPlayer::LocalPlayer().GetSelectedUnits().ForEach([](JassUnit unit) {
        if (JassHero hero = unit) {
          constexpr int value = 998244353;
          hero.SetStrength(value)
            .SetAgility(value)
            .SetIntelligence(value);
        }
      });
      unit2Menu.Display();
    });

    unit2Menu.AddActionButton("给予所选英雄 5000 XP", [=]() {
      JassPlayer::LocalPlayer().GetSelectedUnits().ForEach([](JassUnit unit) {
        if (JassHero hero = unit) {
          hero.AddXP(5000, true);
        }
      });
      unit2Menu.Display();
    });

    unit2Menu.AddSubMenuButton("上一页", unitMenu);

    unit2Menu.AddSubMenuButton("返回主菜单", mainMenu);
    unit2Menu.AddActionButton("退出", []() {});

    for (int ply = static_cast<int>(PLAYER_ID::MIN);
        ply <= static_cast<int>(PLAYER_ID::MAX_WITH_NA); ply++) {
      JassPlayer p{ply}, local = JassPlayer::LocalPlayer();
      if (p.GetSlotState() != PLAYER_SLOT_STATE::PLAYING)
        continue;
      if (p == local)
        continue;

      std::string ply_role;
      switch (p.GetController()) {
        case MAP_CONTROL::USER:
          ply_role = "玩家";
        break;
        case MAP_CONTROL::COMPUTER:
          ply_role = "电脑";
        break;
        case MAP_CONTROL::NEUTRAL:
          ply_role = "中立";
        break;
        default:
          ply_role = "未知";
        break;
      }

      auto *pMenu = new ScriptMenu{};
      pPlayerMenus.push_back(pMenu);
      auto ply_info = War3ColorString(
        std::format("{} ({})", p.GetName(), ply_role),
        p.GetColor()
      );
      pMenu->SetText(ply_info);
      playersMenu.AddSubMenuButton(ply_info, *pMenu);

      pMenu->AddSwitchButton("强制关闭对己同盟", "强制开启对己同盟", [=]() {
        p.SetAllianceBJ(local, ALLIANCE_TYPE_BJ::UNALLIED);
        pMenu->Rebuild();
        pMenu->Display();
      }, [=]() {
        p.SetAllianceBJ(local, ALLIANCE_TYPE_BJ::ALLIED_VISION);
        pMenu->Rebuild();
        pMenu->Display();
      }, [](){ return true; }, p.IsAllyWith(local));

      pMenu->AddSwitchButton("强制关闭对其同盟", "强制开启对其同盟", [=]() {
        local.SetAllianceBJ(p, ALLIANCE_TYPE_BJ::UNALLIED);
        pMenu->Rebuild();
        pMenu->Display();
      }, [=]() {
        local.SetAllianceBJ(p, ALLIANCE_TYPE_BJ::ALLIED);
        pMenu->Rebuild();
        pMenu->Display();
      }, [=]() {
        return p.IsAllyWith(local);
      }, local.IsAllyWith(p));

      pMenu->AddSwitchButton("强制关闭单位共享", "强制开启单位共享", [=]() {
        p.SetAlliance(local, ALLIANCE_TYPE::SHARED_CONTROL, false);
        p.SetAlliance(local, ALLIANCE_TYPE::SHARED_ADVANCED_CONTROL, false);
        pMenu->Rebuild();
        pMenu->Display();
      }, [=]() {
        p.SetAlliance(local, ALLIANCE_TYPE::SHARED_CONTROL, true);
        p.SetAlliance(local, ALLIANCE_TYPE::SHARED_ADVANCED_CONTROL, true);
        pMenu->Rebuild();
        pMenu->Display();
      }, [=]() {
        return p.IsAllyWith(local);
      }, p.GetAlliance(local, ALLIANCE_TYPE::SHARED_ADVANCED_CONTROL));

      pMenu->AddActionButton("返回", [=]() { playersMenu.Display(); });
      pMenu->AddActionButton("退出", [](){});
    }

    playersMenu.AddActionButton("返回", [=]() { mainMenu.Display(); });
    playersMenu.AddActionButton("退出", [](){});

  };

  auto uninitMenus = [](){
    if (pMainMenu) pMainMenu->Clear();
    if (pResMenu) pResMenu->Clear();
    if (pUnitMenu) pUnitMenu->Clear();
    if (pUnit2Menu) pUnit2Menu->Clear();
    delete pMainMenu;
    delete pResMenu;
    delete pUnitMenu;
    delete pUnit2Menu;
    for (auto *p : pPlayerMenus) delete p;
    pMainMenu = nullptr;
    pResMenu = nullptr;
    pUnitMenu = nullptr;
    pUnit2Menu = nullptr;
    pPlayerMenus.clear();
  };

  // discard return value
  RegisterGameEndEvent([&uninitMenus]() {
    init = false;
    uninitMenus();
  });

  // F5 to display main menu
  KeyboardManager::Register([&initMenus]()
  {
    if (!init) {
      init = true;
      initMenus();
    }

    pMainMenu->Display();
  }, VK_F7);

}

void ScriptLoop(void)
{
  KeyboardManager::Check();
}
