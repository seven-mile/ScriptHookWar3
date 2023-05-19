#pragma once

enum class PLAYER_ID {
  NEUTRAL_PASSIVE = 15,
  NEUTRAL_AGGRESSIVE = 12,
  MIN = 1,
  MAX_NORM = 11,
  MAX_WITH_NA = 12,
};

enum class PLAYER_COLOR {
  RED = 0,
  BLUE = 1,
  CYAN = 2,
  PURPLE = 3,
  YELLOW = 4,
  ORANGE = 5,
  GREEN = 6,
  PINK = 7,
  LIGHT_GRAY = 8,
  LIGHT_BLUE = 9,
  AQUA = 10,
  BROWN = 11,
};

enum class RACE {
  HUMAN = 1,
  ORC = 2,
  UNDEAD = 3,
  NIGHTELF = 4,
  DEMON = 5,
  OTHER = 7,
};

enum class GAME_RESULT {
  VICTORY,
  DEFEAT,
  TIE,
  NEUTRAL,
};

enum class ALLIANCE_TYPE {
  PASSIVE,
  HELP_REQUEST,
  HELP_RESPONSE,
  SHARED_XP,
  SHARED_SPELLS,
  SHARED_VISION,
  SHARED_CONTROL,
  SHARED_ADVANCED_CONTROL,
  RESCUABLE,
  SHARED_VISION_FORCED,
};

enum class ALLIANCE_TYPE_BJ {
  UNALLIED,
  UNALLIED_VISION,
  ALLIED,
  ALLIED_VISION,
  ALLIED_UNITS,
  ALLIED_ADVUNITS,
  NEUTRAL,
  NEUTRAL_VISION,
};

enum class DLC_VERSION {
  REIGN_OF_CHAOS,
  FROZEN_THRONE,
};

enum class ATTACK_TYPE {
  NORMAL,
  MELEE,
  PIERCE,
  SIEGE,
  MAGIC,
  CHAOS,
  HERO,
};

enum class DAMAGE_TYPE {
  UNKNOWN = 0,
  NORMAL = 4,
  ENHANCED = 5,
  FIRE = 8,
  COLD = 9,
  LIGHTNING = 10,
  POISON = 11,
  DISEASE = 12,
  DIVINE = 13,
  MAGIC = 14,
  SONIC = 15,
  ACID = 16,
  FORCE = 17,
  DEATH = 18,
  MIND = 19,
  PLANT = 20,
  DEFENSIVE = 21,
  DEMOLITION = 22,
  SLOW_POISON = 23,
  SPIRIT_LINK = 24,
  SHADOW_STRIKE = 25,
  UNIVERSAL = 26,
};

enum class WEAPON_TYPE {
  WHOKNOWS = 0,
  METAL_LIGHT_CHOP = 1,
  METAL_MEDIUM_CHOP = 2,
  METAL_HEAVY_CHOP = 3,
  METAL_LIGHT_SLICE = 4,
  METAL_MEDIUM_SLICE = 5,
  METAL_HEAVY_SLICE = 6,
  METAL_MEDIUM_BASH = 7,
  METAL_HEAVY_BASH = 8,
  METAL_MEDIUM_STAB = 9,
  METAL_HEAVY_STAB = 10,
  WOOD_LIGHT_SLICE = 11,
  WOOD_MEDIUM_SLICE = 12,
  WOOD_HEAVY_SLICE = 13,
  WOOD_LIGHT_BASH = 14,
  WOOD_MEDIUM_BASH = 15,
  WOOD_HEAVY_BASH = 16,
  WOOD_LIGHT_STAB = 17,
  WOOD_MEDIUM_STAB = 18,
  CLAW_LIGHT_SLICE = 19,
  CLAW_MEDIUM_SLICE = 20,
  CLAW_HEAVY_SLICE = 21,
  AXE_MEDIUM_CHOP = 22,
  ROCK_HEAVY_BASH = 23,
};

enum class PATHING_TYPE {
  ANY,
  WALKABILITY,
  FLYABILITY,
  BUILDABILITY,
  PEONHARVESTPATHING,
  BLIGHTPATHING,
  FLOATABILITY,
  AMPHIBIOUSPATHING,
};

enum class PLAYER_SLOT_STATE {
  EMPTY,
  PLAYING,
  LEFT,
};

enum class MAP_CONTROL {
  USER,
  COMPUTER,
  RESCUABLE,
  NEUTRAL,
  CREEP,
  NONE,
};

enum class GAME_STATE {
  DIVINE_INTERVENTION,
  DISCONNECTED,
  TIME_OF_DAY,
};

enum class PLAYER_STATE {
  GAME_RESULT,
  RESOURCE_GOLD,
  RESOURCE_LUMBER,
  RESOURCE_HERO_TOKENS,
  RESOURCE_FOOD_CAP,
  RESOURCE_FOOD_USED,
  FOOD_CAP_CEILING,
  GIVES_BOUNTY,
  ALLIED_VICTORY,
  PLACED,
  OBSERVER_ON_DEATH,
  OBSERVER,
  UNFOLLOWABLE,
  GOLD_UPKEEP_RATE,
  LUMBER_UPKEEP_RATE,
  GOLD_GATHERED,
  LUMBER_GATHERED,
  NO_CREEP_SLEEP = 25,
};

enum class UNIT_STATE {
  LIFE,
  MAX_LIFE,
  MANA,
  MAX_MANA,
};

enum class AI_DIFFICULTY {
  NEWBIE,
  NORMAL,
  INSANE,
};

enum class PLAYER_SCORE {
  UNITS_TRAINED,
  UNITS_KILLED,
  STRUCT_BUILT,
  STRUCT_RAZED,
  TECH_PERCENT,
  FOOD_MAXPROD,
  FOOD_MAXUSED,
  HEROES_KILLED,
  ITEMS_GAINED,
  MERCS_HIRED,
  GOLD_MINED_TOTAL,
  GOLD_MINED_UPKEEP,
  GOLD_LOST_UPKEEP,
  GOLD_LOST_TAX,
  GOLD_GIVEN,
  GOLD_RECEIVED,
  LUMBER_TOTAL,
  LUMBER_LOST_UPKEEP,
  LUMBER_LOST_TAX,
  LUMBER_GIVEN,
  LUMBER_RECEIVED,
  UNIT_TOTAL,
  HERO_TOTAL,
  RESOURCE_TOTAL,
  TOTAL,
};

enum class LIMIT_OP {
  LESS_THAN,
  LESS_THAN_OR_EQUAL,
  EQUAL,
  GREATER_THAN_OR_EQUAL,
  GREATER_THAN,
  NOT_EQUAL,
};

enum class UNIT_TYPE {
  HERO,
  DEAD,
  STRUCTURE,

  FLYING,
  GROUND,

  ATTACKS_FLYING,
  ATTACKS_GROUND,

  MELEE_ATTACKER,
  RANGED_ATTACKER,

  GIANT,
  SUMMONED,
  STUNNED,
  PLAGUED,
  SNARED,

  UNDEAD,
  MECHANICAL,
  PEON,
  SAPPER,
  TOWNHALL,
  ANCIENT,

  TAUREN,
  POISONED,
  POLYMORPHED,
  SLEEPING,
  RESISTANT,
  ETHEREAL,
  MAGIC_IMMUNE,
};

enum class ITEM_TYPE {
  PERMANENT,
  CHARGED,
  POWERUP,
  ARTIFACT,
  PURCHASABLE,
  CAMPAIGN,
  MISCELLANEOUS,
  UNKNOWN,
  ANY,
};

enum class FOG_STATE {
  MASKED = 1,
  FOGGED = 2,
  VISIBLE = 4,
};

// Event Id

//===================================================
// For use with TriggerRegisterGameEvent
//===================================================
enum class EVENT_GAME {
  VICTORY = 0,
  END_LEVEL = 1,

  VARIABLE_LIMIT = 2,
  STATE_LIMIT = 3,

  TIMER_EXPIRED = 4,

  ENTER_REGION = 5,
  LEAVE_REGION = 6,

  TRACKABLE_HIT = 7,
  TRACKABLE_TRACK = 8,

  SHOW_SKILL = 9,
  BUILD_SUBMENU = 10,

  LOADED = 256,
  TOURNAMENT_FINISH_SOON = 257,
  TOURNAMENT_FINISH_NOW = 258,
  SAVE = 259,
};

//===================================================
// For use with TriggerRegisterPlayerEvent
//===================================================
enum class EVENT_PLAYER {
  STATE_LIMIT = 11,
  ALLIANCE_CHANGED = 12,

  DEFEAT = 13,
  VICTORY = 14,
  LEAVE = 15,
  CHAT = 16,
  END_CINEMATIC = 17,

  ARROW_LEFT_DOWN = 261,
  ARROW_LEFT_UP = 262,
  ARROW_RIGHT_DOWN = 263,
  ARROW_RIGHT_UP = 264,
  ARROW_DOWN_DOWN = 265,
  ARROW_DOWN_UP = 266,
  ARROW_UP_DOWN = 267,
  ARROW_UP_UP = 268,
};

//===================================================
// For use with TriggerRegisterPlayerUnitEvent
//===================================================
enum class EVENT_PLAYER_UNIT {
  ATTACKED = 18,
  RESCUED = 19,

  DEATH = 20,
  DECAY = 21,

  DETECTED = 22,
  HIDDEN = 23,

  SELECTED = 24,
  DESELECTED = 25,

  CONSTRUCT_START = 26,
  CONSTRUCT_CANCEL = 27,
  CONSTRUCT_FINISH = 28,

  UPGRADE_START = 29,
  UPGRADE_CANCEL = 30,
  UPGRADE_FINISH = 31,

  TRAIN_START = 32,
  TRAIN_CANCEL = 33,
  TRAIN_FINISH = 34,

  RESEARCH_START = 35,
  RESEARCH_CANCEL = 36,
  RESEARCH_FINISH = 37,
  ISSUED_ORDER = 38,
  ISSUED_POINT_ORDER = 39,
  ISSUED_TARGET_ORDER = 40,
  ISSUED_UNIT_ORDER = 40, // for compat

  SUMMON = 47,
  DROP_ITEM = 48,
  PICKUP_ITEM = 49,
  USE_ITEM = 50,

  LOADED = 51,

  SELL = 269,
  CHANGE_OWNER = 270,
  SELL_ITEM = 271,
  SPELL_CHANNEL = 272,
  SPELL_CAST = 273,
  SPELL_EFFECT = 274,
  SPELL_FINISH = 275,
  SPELL_ENDCAST = 276,
  PAWN_ITEM = 277,
};

enum class EVENT_PLAYER_HERO {
  LEVEL = 41,
  SKILL = 42,

  REVIVABLE = 43,

  REVIVE_START = 44,
  REVIVE_CANCEL = 45,
  REVIVE_FINISH = 46,
};

//===================================================
// For use with TriggerRegisterUnitEvent
//===================================================

enum class EVENT_UNIT {
  DAMAGED = 52,
  DEATH = 53,
  DECAY = 54,
  DETECTED = 55,
  HIDDEN = 56,
  SELECTED = 57,
  DESELECTED = 58,

  STATE_LIMIT = 59,

  // Events which may have a filter for the "other unit"
  //
  ACQUIRED_TARGET = 60,
  TARGET_IN_RANGE = 61,
  ATTACKED = 62,
  RESCUED = 63,

  CONSTRUCT_CANCEL = 64,
  CONSTRUCT_FINISH = 65,

  UPGRADE_START = 66,
  UPGRADE_CANCEL = 67,
  UPGRADE_FINISH = 68,

  // Events which involve the specified unit performing
  // training of other units
  //
  TRAIN_START = 69,
  TRAIN_CANCEL = 70,
  TRAIN_FINISH = 71,

  RESEARCH_START = 72,
  RESEARCH_CANCEL = 73,
  RESEARCH_FINISH = 74,

  ISSUED_ORDER = 75,
  ISSUED_POINT_ORDER = 76,
  ISSUED_TARGET_ORDER = 77,

  HERO_LEVEL = 78,
  HERO_SKILL = 79,

  SUMMON = 84,

  DROP_ITEM = 85,
  PICKUP_ITEM = 86,
  USE_ITEM = 87,

  LOADED = 88,

  SELL = 286,
  CHANGE_OWNER = 287,
  SELL_ITEM = 288,
  SPELL_CHANNEL = 289,
  SPELL_CAST = 290,
  SPELL_EFFECT = 291,
  SPELL_FINISH = 292,
  SPELL_ENDCAST = 293,
  PAWN_ITEM = 294,
};

enum class EVENT_HERO {
  HERO_REVIVABLE = 80,
  HERO_REVIVE_START = 81,
  HERO_REVIVE_CANCEL = 82,
  HERO_REVIVE_FINISH = 83,
};

enum class EVENT_WIDGET {
  DEATH = 89,
};

enum class EVENT_DIALOG_BUTTON {
  CLICK = 90,
};

enum class EVENT_DIALOG {
  CLICK = 91,
};

// Order Ids
enum class ORDER_ID {
  absorb = 852529,
  acidbomb = 852662,
  acolyteharvest = 852185,
  AImove = 851988,
  ambush = 852131,
  ancestralspirit = 852490,
  ancestralspirittarget = 852491,
  animatedead = 852217,
  antimagicshell = 852186,
  attack = 851983,
  attackground = 851984,
  attackonce = 851985,
  attributemodskill = 852576,
  auraunholy = 852215,
  auravampiric = 852216,
  autodispel = 852132,
  autodispeloff = 852134,
  autodispelon = 852133,
  autoentangle = 852505,
  autoentangleinstant = 852506,
  autoharvestgold = 852021,
  autoharvestlumber = 852022,
  avatar = 852086,
  avengerform = 852531,
  awaken = 852466,
  banish = 852486,
  barkskin = 852135,
  barkskinoff = 852137,
  barkskinon = 852136,
  battleroar = 852099,
  battlestations = 852099,
  bearform = 852138,
  berserk = 852100,
  blackarrow = 852577,
  blackarrowoff = 852579,
  blackarrowon = 852578,
  blight = 852187,
  blink = 852525,
  blizzard = 852089,
  bloodlust = 852101,
  bloodlustoff = 852103,
  bloodluston = 852102,
  board = 852043,
  breathoffire = 852580,
  breathoffrost = 852560,
  build = 851994,
  burrow = 852533,
  cannibalize = 852188,
  carrionscarabs = 852551,
  carrionscarabsinstant = 852554,
  carrionscarabsoff = 852553,
  carrionscarabson = 852552,
  carrionswarm = 852218,
  chainlightning = 852119,
  channel = 852600,
  charm = 852581,
  chemicalrage = 852663,
  cloudoffog = 852473,
  clusterrockets = 852652,
  coldarrows = 852244,
  coldarrowstarg = 852243,
  controlmagic = 852474,
  corporealform = 852493,
  corrosivebreath = 852140,
  coupleinstant = 852508,
  coupletarget = 852507,
  creepanimatedead = 852246,
  creepdevour = 852247,
  creepheal = 852248,
  creephealoff = 852250,
  creephealon = 852249,
  creepthunderbolt = 852252,
  creepthunderclap = 852253,
  cripple = 852189,
  curse = 852190,
  curseoff = 852192,
  curseon = 852191,
  cyclone = 852144,
  darkconversion = 852228,
  darkportal = 852229,
  darkritual = 852219,
  darksummoning = 852220,
  deathanddecay = 852221,
  deathcoil = 852222,
  deathpact = 852223,
  decouple = 852509,
  defend = 852055,
  detectaoe = 852015,
  detonate = 852145,
  devour = 852104,
  devourmagic = 852536,
  disassociate = 852240,
  disenchant = 852495,
  dismount = 852470,
  dispel = 852057,
  divineshield = 852090,
  doom = 852583,
  drain = 852487,
  dreadlordinferno = 852224,
  dropitem = 852001,
  drunkenhaze = 852585,
  earthquake = 852121,
  eattree = 852146,
  elementalfury = 852586,
  ensnare = 852106,
  ensnareoff = 852108,
  ensnareon = 852107,
  entangle = 852147,
  entangleinstant = 852148,
  entanglingroots = 852171,
  etherealform = 852496,
  evileye = 852105,
  faeriefire = 852149,
  faeriefireoff = 852151,
  faeriefireon = 852150,
  fanofknives = 852526,
  farsight = 852122,
  fingerofdeath = 852230,
  firebolt = 852231,
  flamestrike = 852488,
  flamingarrows = 852174,
  flamingarrowstarg = 852173,
  flamingattack = 852540,
  flamingattacktarg = 852539,
  flare = 852060,
  forceboard = 852044,
  forceofnature = 852176,
  forkedlightning = 852586,
  freezingbreath = 852195,
  frenzy = 852561,
  frenzyoff = 852563,
  frenzyon = 852562,
  frostarmor = 852225,
  frostarmoroff = 852459,
  frostarmoron = 852458,
  frostnova = 852226,
  getitem = 851981,
  gold2lumber = 852233,
  grabtree = 852511,
  harvest = 852018,
  heal = 852063,
  healingspray = 852664,
  healingward = 852109,
  healingwave = 852501,
  healoff = 852065,
  healon = 852064,
  hex = 852502,
  holdposition = 851993,
  holybolt = 852092,
  howlofterror = 852588,
  humanbuild = 851995,
  immolation = 852177,
  impale = 852555,
  incineratearrow = 852670,
  incineratearrowoff = 852672,
  incineratearrowon = 852671,
  inferno = 852232,
  innerfire = 852066,
  innerfireoff = 852068,
  innerfireon = 852067,
  instant = 852200,
  invisibility = 852069,
  lavamonster = 852667,
  lightningshield = 852110,
  load = 852046,
  loadarcher = 852142,
  loadcorpse = 852050,
  loadcorpseinstant = 852053,
  locustswarm = 852556,
  lumber2gold = 852234,
  magicdefense = 852478,
  magicleash = 852480,
  magicundefense = 852479,
  manaburn = 852179,
  manaflareoff = 852513,
  manaflareon = 852512,
  manashieldoff = 852590,
  manashieldon = 852589,
  massteleport = 852093,
  mechanicalcritter = 852564,
  metamorphosis = 852180,
  militia = 852072,
  militiaconvert = 852071,
  militiaoff = 852073,
  militiaunconvert = 852651,
  mindrot = 852565,
  mirrorimage = 852123,
  monsoon = 852591,
  mount = 852469,
  mounthippogryph = 852143,
  move = 851986,
  nagabuild = 852467,
  neutraldetectaoe = 852023,
  neutralinteract = 852566,
  neutralspell = 852630,
  nightelfbuild = 851997,
  orcbuild = 851996,
  parasite = 852601,
  parasiteoff = 852603,
  parasiteon = 852602,
  patrol = 851990,
  phaseshift = 852514,
  phaseshiftinstant = 852517,
  phaseshiftoff = 852516,
  phaseshifton = 852515,
  phoenixfire = 852481,
  phoenixmorph = 852482,
  poisonarrows = 852255,
  poisonarrowstarg = 852254,
  polymorph = 852074,
  possession = 852196,
  preservation = 852568,
  purge = 852111,
  rainofchaos = 852237,
  rainoffire = 852238,
  raisedead = 852197,
  raisedeadoff = 852199,
  raisedeadon = 852198,
  ravenform = 852155,
  recharge = 852157,
  rechargeoff = 852159,
  rechargeon = 852158,
  rejuvination = 852160,
  renew = 852161,
  renewoff = 852163,
  renewon = 852162,
  repair = 852024,
  repairoff = 852026,
  repairon = 852025,
  replenish = 852542,
  replenishlife = 852545,
  replenishlifeoff = 852547,
  replenishlifeon = 852546,
  replenishmana = 852548,
  replenishmanaoff = 852550,
  replenishmanaon = 852549,
  replenishoff = 852544,
  replenishon = 852543,
  request_hero = 852239,
  requestsacrifice = 852201,
  restoration = 852202,
  restorationoff = 852204,
  restorationon = 852203,
  resumebuild = 851999,
  resumeharvesting = 852017,
  resurrection = 852094,
  returnresources = 852020,
  revenge = 852241,
  revive = 852039,
  roar = 852164,
  robogoblin = 852656,
  root = 852165,
  sacrifice = 852205,
  sanctuary = 852569,
  scout = 852181,
  selfdestruct = 852040,
  selfdestructoff = 852042,
  selfdestructon = 852041,
  sentinel = 852182,
  setrally = 851980,
  shadowsight = 852570,
  shadowstrike = 852527,
  shockwave = 852125,
  silence = 852592,
  sleep = 852227,
  slow = 852075,
  slowoff = 852077,
  slowon = 852076,
  smart = 851971,
  soulburn = 852668,
  soulpreservation = 852242,
  spellshield = 852571,
  spellshieldaoe = 852572,
  spellsteal = 852483,
  spellstealoff = 852485,
  spellstealon = 852484,
  spies = 852235,
  spiritlink = 852499,
  spiritofvengeance = 852528,
  spirittroll = 852573,
  spiritwolf = 852126,
  stampede = 852593,
  standdown = 852113,
  starfall = 852183,
  stasistrap = 852114,
  steal = 852574,
  stomp = 852127,
  stoneform = 852206,
  stop = 851972,
  submerge = 852604,
  summonfactory = 852658,
  summongrizzly = 852594,
  summonphoenix = 852489,
  summonquillbeast = 852595,
  summonwareagle = 852596,
  tankdroppilot = 852079,
  tankloadpilot = 852080,
  tankpilot = 852081,
  taunt = 852520,
  thunderbolt = 852095,
  thunderclap = 852096,
  tornado = 852597,
  townbelloff = 852083,
  townbellon = 852082,
  tranquility = 852184,
  transmute = 852665,
  unavatar = 852087,
  unavengerform = 852532,
  unbearform = 852139,
  unburrow = 852534,
  uncoldarrows = 852245,
  uncorporealform = 852494,
  undeadbuild = 851998,
  undefend = 852056,
  undivineshield = 852091,
  unetherealform = 852497,
  unflamingarrows = 852175,
  unflamingattack = 852541,
  unholyfrenzy = 852209,
  unimmolation = 852178,
  unload = 852047,
  unloadall = 852048,
  unloadallcorpses = 852054,
  unloadallinstant = 852049,
  unpoisonarrows = 852256,
  unravenform = 852156,
  unrobogoblin = 852657,
  unroot = 852166,
  unstableconcoction = 852500,
  unstoneform = 852207,
  unsubmerge = 852605,
  unsummon = 852210,
  unwindwalk = 852130,
  vengeance = 852521,
  vengeanceinstant = 852524,
  vengeanceoff = 852523,
  vengeanceon = 852522,
  volcano = 852669,
  voodoo = 852503,
  ward = 852504,
  waterelemental = 852097,
  wateryminion = 852598,
  web = 852211,
  weboff = 852213,
  webon = 852212,
  whirlwind = 852128,
  windwalk = 852129,
  wispharvest = 852214,

  scrollofspeed = 852285,
  cancel = 851976,
  moveslot1 = 852002,
  moveslot2 = 852003,
  moveslot3 = 852004,
  moveslot4 = 852005,
  moveslot5 = 852006,
  moveslot6 = 852007,
  useslot1 = 852008,
  useslot2 = 852009,
  useslot3 = 852010,
  useslot4 = 852011,
  useslot5 = 852012,
  useslot6 = 852013,
  skillmenu = 852000,
  stunned = 851973,

  instant1 = 851991,
  instant2 = 851987,
  instant3 = 851975,
  instant4 = 852019,
};

struct RGBAColor {
  uint8_t r, g, b, a;
};

inline RGBAColor PlayerColor2RGBA(PLAYER_COLOR color) {
  switch (color) {
  case PLAYER_COLOR::RED:
    return {255, 3, 3, 255};
  case PLAYER_COLOR::BLUE:
    return {1, 66, 255, 255};
  case PLAYER_COLOR::CYAN:
    return {28, 230, 185, 255};
  case PLAYER_COLOR::PURPLE:
    return {84, 0, 128, 255};
  case PLAYER_COLOR::YELLOW:
    return {255, 255, 0, 255};
  case PLAYER_COLOR::ORANGE:
    return {255, 138, 15, 255};
  case PLAYER_COLOR::GREEN:
    return {32, 192, 0, 255};
  case PLAYER_COLOR::PINK:
    return {230, 90, 175, 255};
  case PLAYER_COLOR::LIGHT_GRAY:
    return {150, 150, 150, 255};
  case PLAYER_COLOR::LIGHT_BLUE:
    return {126, 191, 241, 255};
  case PLAYER_COLOR::AQUA:
    return {16, 98, 70, 255};
  case PLAYER_COLOR::BROWN:
    return {78, 42, 4, 255};
  default:
    return {255, 255, 255, 255}; // white fallback for passive players
  }
}
