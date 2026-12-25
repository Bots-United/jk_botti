//
// JK_Botti - tests for bot_client.cpp
//
// test_bot_client.cpp
//
// Tests the state-machine message parsers: WeaponList, CurrentWeapon,
// AmmoX, AmmoPickup, ItemPickup, Damage, DeathMsg, ScreenFade.
//

#include <stdlib.h>
#include <math.h>

#include <extdll.h>
#include <dllapi.h>
#include <h_export.h>
#include <meta_api.h>
#include <shake.h>

#include "bot.h"
#include "bot_client.h"
#include "bot_weapons.h"

#include "engine_mock.h"
#include "test_common.h"

// Stubs for symbols not in engine_mock
int bot_taunt_count = 0;
int recent_bot_taunt[5] = {};
bot_chat_t bot_taunt[MAX_BOT_CHAT];

qboolean FPredictedVisible(bot_t &pBot) { (void)pBot; return FALSE; }

// weapon_defs is defined in bot_client.o
extern bot_weapon_t weapon_defs[MAX_WEAPONS];

// ============================================================
// Helpers for feeding state-machine messages
// ============================================================

// Send an int value as a message parameter (casts to void*)
static void msg_int(void (*fn)(void *, int), int bot_index, int val)
{
   fn((void *)&val, bot_index);
}

// Send a string value as a message parameter
static void msg_str(void (*fn)(void *, int), int bot_index, const char *val)
{
   fn((void *)val, bot_index);
}

// Send a float value as a message parameter
static void msg_float(void (*fn)(void *, int), int bot_index, float val)
{
   fn((void *)&val, bot_index);
}

static void send_WeaponList(const char *name, int ammo1, int ammo2, int id)
{
   BotClient_MessageBegin();
   msg_str(BotClient_Valve_WeaponList, 0, name);
   msg_int(BotClient_Valve_WeaponList, 0, ammo1);
   msg_int(BotClient_Valve_WeaponList, 0, 100);   // ammo1max
   msg_int(BotClient_Valve_WeaponList, 0, ammo2);
   msg_int(BotClient_Valve_WeaponList, 0, 10);    // ammo2max
   msg_int(BotClient_Valve_WeaponList, 0, 1);     // slot
   msg_int(BotClient_Valve_WeaponList, 0, 2);     // position
   msg_int(BotClient_Valve_WeaponList, 0, id);
   msg_int(BotClient_Valve_WeaponList, 0, 0);     // flags
}

static void send_ints(void (*fn)(void *, int), int bot_index, const int *values, int count)
{
   BotClient_MessageBegin();
   for (int i = 0; i < count; i++)
      msg_int(fn, bot_index, values[i]);
}

static void send_CurrentWeapon(int bot_index, int active, int id, int clip)
{
   const int values[] = { active, id, clip };
   send_ints(BotClient_Valve_CurrentWeapon, bot_index, values, 3);
}

static void send_ammo(void (*fn)(void *, int), int bot_index, int ammo_index, int ammount)
{
   const int values[] = { ammo_index, ammount };
   send_ints(fn, bot_index, values, 2);
}

static void send_ScreenFade(int bot_index, float duration, float hold, int flags, int alpha)
{
   const int values[] = { (int)(duration * 4096), (int)(hold * 4096), flags, 255, 128, 0, alpha };
   send_ints(BotClient_Valve_ScreenFade, bot_index, values, 7);
}

// ============================================================
// WeaponList tests
// ============================================================

static int test_WeaponList_basic(void)
{
   TEST("WeaponList: registers weapon definition");
   mock_reset();
   BotClient_MessageBegin();

   int bi = 0;  // bot_index (not used by WeaponList but required param)

   // WeaponList expects 9 calls: classname, ammo1, ammo1max, ammo2, ammo2max,
   // slot, position, id, flags
   msg_str(BotClient_Valve_WeaponList, bi, "weapon_shotgun");  // state 0: classname
   msg_int(BotClient_Valve_WeaponList, bi, 3);                 // state 1: iAmmo1
   msg_int(BotClient_Valve_WeaponList, bi, 125);               // state 2: iAmmo1Max
   msg_int(BotClient_Valve_WeaponList, bi, -1);                // state 3: iAmmo2
   msg_int(BotClient_Valve_WeaponList, bi, -1);                // state 4: iAmmo2Max
   msg_int(BotClient_Valve_WeaponList, bi, 2);                 // state 5: iSlot
   msg_int(BotClient_Valve_WeaponList, bi, 1);                 // state 6: iPosition
   msg_int(BotClient_Valve_WeaponList, bi, VALVE_WEAPON_SHOTGUN); // state 7: iId
   msg_int(BotClient_Valve_WeaponList, bi, 0);                 // state 8: iFlags

   ASSERT_STR(weapon_defs[VALVE_WEAPON_SHOTGUN].szClassname, "weapon_shotgun");
   ASSERT_INT(weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1, 3);
   ASSERT_INT(weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1Max, 125);
   ASSERT_INT(weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo2, -1);
   ASSERT_INT(weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo2Max, -1);
   ASSERT_INT(weapon_defs[VALVE_WEAPON_SHOTGUN].iSlot, 2);
   ASSERT_INT(weapon_defs[VALVE_WEAPON_SHOTGUN].iPosition, 1);
   ASSERT_INT(weapon_defs[VALVE_WEAPON_SHOTGUN].iId, VALVE_WEAPON_SHOTGUN);
   ASSERT_INT(weapon_defs[VALVE_WEAPON_SHOTGUN].iFlags, 0);

   PASS();
   return 0;
}

static int test_WeaponList_multiple(void)
{
   TEST("WeaponList: multiple weapons registered correctly");
   mock_reset();
   BotClient_MessageBegin();

   int bi = 0;

   // Register glock
   msg_str(BotClient_Valve_WeaponList, bi, "weapon_9mmhandgun");
   msg_int(BotClient_Valve_WeaponList, bi, 1);   // ammo1
   msg_int(BotClient_Valve_WeaponList, bi, 250);  // ammo1max
   msg_int(BotClient_Valve_WeaponList, bi, -1);   // ammo2
   msg_int(BotClient_Valve_WeaponList, bi, -1);   // ammo2max
   msg_int(BotClient_Valve_WeaponList, bi, 1);    // slot
   msg_int(BotClient_Valve_WeaponList, bi, 0);    // position
   msg_int(BotClient_Valve_WeaponList, bi, VALVE_WEAPON_GLOCK); // id
   msg_int(BotClient_Valve_WeaponList, bi, 0);    // flags

   // Register crowbar
   BotClient_MessageBegin();
   msg_str(BotClient_Valve_WeaponList, bi, "weapon_crowbar");
   msg_int(BotClient_Valve_WeaponList, bi, -1);   // ammo1
   msg_int(BotClient_Valve_WeaponList, bi, -1);   // ammo1max
   msg_int(BotClient_Valve_WeaponList, bi, -1);   // ammo2
   msg_int(BotClient_Valve_WeaponList, bi, -1);   // ammo2max
   msg_int(BotClient_Valve_WeaponList, bi, 0);    // slot
   msg_int(BotClient_Valve_WeaponList, bi, 0);    // position
   msg_int(BotClient_Valve_WeaponList, bi, VALVE_WEAPON_CROWBAR); // id
   msg_int(BotClient_Valve_WeaponList, bi, 0);    // flags

   ASSERT_STR(weapon_defs[VALVE_WEAPON_GLOCK].szClassname, "weapon_9mmhandgun");
   ASSERT_INT(weapon_defs[VALVE_WEAPON_GLOCK].iAmmo1, 1);

   ASSERT_STR(weapon_defs[VALVE_WEAPON_CROWBAR].szClassname, "weapon_crowbar");
   ASSERT_INT(weapon_defs[VALVE_WEAPON_CROWBAR].iAmmo1, -1);

   PASS();
   return 0;
}

static int test_WeaponList_bad_index(void)
{
   TEST("WeaponList: bad weapon and ammo indices are rejected");
   mock_reset();

   bot_weapon_t old_defs[MAX_WEAPONS];
   memcpy(old_defs, weapon_defs, sizeof(old_defs));

   send_WeaponList("weapon_bad", 1, 1, -1);
   send_WeaponList("weapon_bad", 1, 1, MAX_WEAPONS);
   send_WeaponList("weapon_bad", 1, 1, 1000000);
   ASSERT_INT(memcmp(old_defs, weapon_defs, sizeof(old_defs)), 0);

   send_WeaponList("weapon_mp5", 255, MAX_AMMO_SLOTS, MAX_WEAPONS - 1);
   ASSERT_STR(weapon_defs[MAX_WEAPONS - 1].szClassname, "weapon_mp5");
   ASSERT_INT(weapon_defs[MAX_WEAPONS - 1].iAmmo1, -1);
   ASSERT_INT(weapon_defs[MAX_WEAPONS - 1].iAmmo2, -1);

   send_WeaponList("weapon_mp5", -2, MAX_AMMO_SLOTS - 1, MAX_WEAPONS - 1);
   ASSERT_INT(weapon_defs[MAX_WEAPONS - 1].iAmmo1, -1);
   ASSERT_INT(weapon_defs[MAX_WEAPONS - 1].iAmmo2, MAX_AMMO_SLOTS - 1);

   PASS();
   return 0;
}

static int test_message_length_is_not_trusted(void)
{
   TEST("Parsers: short and long messages do not shift the next");
   mock_reset();

   bots[0].pEdict = mock_alloc_edict();
   weapon_defs[0].iAmmo1 = -1;
   weapon_defs[0].iAmmo2 = -1;

   // message ends early
   const int values[] = { 5, 50, 6, 60 };
   send_ints(BotClient_Valve_AmmoX, 0, values, 1);
   send_ammo(BotClient_Valve_AmmoX, 0, 7, 70);
   ASSERT_INT(bots[0].m_rgAmmo[5], 0);
   ASSERT_INT(bots[0].m_rgAmmo[7], 70);

   // message has more fields than expected
   send_ints(BotClient_Valve_AmmoX, 0, values, 4);
   ASSERT_INT(bots[0].m_rgAmmo[5], 50);
   ASSERT_INT(bots[0].m_rgAmmo[6], 0);

   // string is expected first in the next message
   int extra = 1;
   send_WeaponList("weapon_python", 2, -1, VALVE_WEAPON_PYTHON);
   BotClient_Valve_WeaponList(&extra, 0);
   send_WeaponList("weapon_rpg", 4, -1, VALVE_WEAPON_RPG);
   ASSERT_STR(weapon_defs[VALVE_WEAPON_RPG].szClassname, "weapon_rpg");
   ASSERT_INT(weapon_defs[VALVE_WEAPON_RPG].iAmmo1, 4);

   PASS();
   return 0;
}

// ============================================================
// CurrentWeapon tests
// ============================================================

static int test_CurrentWeapon_active(void)
{
   TEST("CurrentWeapon: active weapon sets bot state");
   mock_reset();
   BotClient_MessageBegin();
   InitWeaponSelect(SUBMOD_HLDM);

   int bi = 0;

   // Setup: register shotgun in weapon_defs
   memset(&weapon_defs[VALVE_WEAPON_SHOTGUN], 0, sizeof(weapon_defs[0]));
   weapon_defs[VALVE_WEAPON_SHOTGUN].iId = VALVE_WEAPON_SHOTGUN;
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1 = 3;
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo2 = -1;

   // Give the bot some ammo
   bots[bi].m_rgAmmo[3] = 40;  // ammo index 3 = buckshot

   // Setup edict for the bot
   edict_t *bot_edict = mock_alloc_edict();
   bots[bi].pEdict = bot_edict;

   // Send CurrentWeapon: iState=1 (active), iId=SHOTGUN, iClip=8
   msg_int(BotClient_Valve_CurrentWeapon, bi, 1);   // state 0: iState = active
   msg_int(BotClient_Valve_CurrentWeapon, bi, VALVE_WEAPON_SHOTGUN); // state 1: iId
   msg_int(BotClient_Valve_CurrentWeapon, bi, 8);    // state 2: iClip

   ASSERT_INT(bots[bi].current_weapon.iId, VALVE_WEAPON_SHOTGUN);
   ASSERT_INT(bots[bi].current_weapon.iClip, 8);
   ASSERT_INT(bots[bi].current_weapon.iAmmo1, 40);

   PASS();
   return 0;
}

static int test_CurrentWeapon_inactive(void)
{
   TEST("CurrentWeapon: inactive weapon (state=0) no update");
   mock_reset();
   BotClient_MessageBegin();
   InitWeaponSelect(SUBMOD_HLDM);

   int bi = 0;
   edict_t *bot_edict = mock_alloc_edict();
   bots[bi].pEdict = bot_edict;

   // Set initial weapon
   bots[bi].current_weapon.iId = VALVE_WEAPON_CROWBAR;
   bots[bi].current_weapon.iClip = 0;

   // Send CurrentWeapon with iState=0 (inactive)
   msg_int(BotClient_Valve_CurrentWeapon, bi, 0);   // state 0: iState = inactive
   msg_int(BotClient_Valve_CurrentWeapon, bi, VALVE_WEAPON_SHOTGUN);
   msg_int(BotClient_Valve_CurrentWeapon, bi, 8);

   // Should NOT update (iState != 1)
   ASSERT_INT(bots[bi].current_weapon.iId, VALVE_WEAPON_CROWBAR);

   PASS();
   return 0;
}

static int test_CurrentWeapon_bad_id(void)
{
   TEST("CurrentWeapon: bad weapon id is ignored");
   mock_reset();
   InitWeaponSelect(SUBMOD_HLDM);

   bots[0].pEdict = mock_alloc_edict();
   bots[0].current_weapon.iId = VALVE_WEAPON_CROWBAR;

   send_CurrentWeapon(0, 1, -1, 5);
   ASSERT_INT(bots[0].current_weapon.iId, VALVE_WEAPON_CROWBAR);
   send_CurrentWeapon(0, 1, MAX_WEAPONS, 5);
   ASSERT_INT(bots[0].current_weapon.iId, VALVE_WEAPON_CROWBAR);

   PASS();
   return 0;
}

static int test_CurrentWeapon_not_selectable(void)
{
   TEST("CurrentWeapon: tripmine forgets the previous weapon index");
   mock_reset();
   InitWeaponSelect(SUBMOD_HLDM);

   bots[0].pEdict = mock_alloc_edict();
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1 = 3;
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo2 = -1;
   weapon_defs[VALVE_WEAPON_TRIPMINE].iAmmo1 = 9;
   weapon_defs[VALVE_WEAPON_TRIPMINE].iAmmo2 = -1;

   send_CurrentWeapon(0, 1, VALVE_WEAPON_SHOTGUN, 8);
   ASSERT_TRUE(bots[0].current_weapon_index >= 0);
   ASSERT_INT(weapon_select[bots[0].current_weapon_index].iId, VALVE_WEAPON_SHOTGUN);

   send_CurrentWeapon(0, 1, VALVE_WEAPON_TRIPMINE, -1);
   ASSERT_INT(bots[0].current_weapon.iId, VALVE_WEAPON_TRIPMINE);
   ASSERT_INT(bots[0].current_weapon_index, -1);

   PASS();
   return 0;
}

// ============================================================
// AmmoX tests
// ============================================================

static int test_AmmoX_updates_reserve(void)
{
   TEST("AmmoX: updates ammo reserve and current weapon ammo");
   mock_reset();
   BotClient_MessageBegin();

   int bi = 0;
   edict_t *bot_edict = mock_alloc_edict();
   bots[bi].pEdict = bot_edict;

   // Setup: bot has glock (ammo1 index = 1)
   bots[bi].current_weapon.iId = VALVE_WEAPON_GLOCK;
   weapon_defs[VALVE_WEAPON_GLOCK].iAmmo1 = 1;
   weapon_defs[VALVE_WEAPON_GLOCK].iAmmo2 = -1;

   // Send AmmoX: index=1, amount=200
   msg_int(BotClient_Valve_AmmoX, bi, 1);    // state 0: ammo index
   msg_int(BotClient_Valve_AmmoX, bi, 200);  // state 1: amount

   ASSERT_INT(bots[bi].m_rgAmmo[1], 200);
   ASSERT_INT(bots[bi].current_weapon.iAmmo1, 200);

   PASS();
   return 0;
}

static int test_ammo_bad_index(void)
{
   TEST("AmmoX, AmmoPickup: bad ammo index is ignored");
   mock_reset();

   bots[1].pEdict = mock_alloc_edict();
   bots[1].need_to_initialize = TRUE;

   bot_t old_bots[3];
   memcpy((void *)old_bots, (void *)bots, sizeof(old_bots));

   send_ammo(BotClient_Valve_AmmoX, 1, -1, 77);
   send_ammo(BotClient_Valve_AmmoX, 1, MAX_AMMO_SLOTS, 77);
   send_ammo(BotClient_Valve_AmmoPickup, 1, -1, 77);
   send_ammo(BotClient_Valve_AmmoPickup, 1, MAX_AMMO_SLOTS, 77);
   ASSERT_INT(memcmp((void *)old_bots, (void *)bots, sizeof(old_bots)), 0);

   send_ammo(BotClient_Valve_AmmoX, 1, MAX_AMMO_SLOTS - 1, 77);
   ASSERT_INT(bots[1].m_rgAmmo[MAX_AMMO_SLOTS - 1], 77);

   PASS();
   return 0;
}

// ============================================================
// AmmoPickup tests
// ============================================================

static int test_AmmoPickup_updates(void)
{
   TEST("AmmoPickup: updates ammo reserve");
   mock_reset();
   BotClient_MessageBegin();

   int bi = 0;
   edict_t *bot_edict = mock_alloc_edict();
   bots[bi].pEdict = bot_edict;

   bots[bi].current_weapon.iId = VALVE_WEAPON_SHOTGUN;
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1 = 3;
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo2 = -1;

   // Send AmmoPickup: index=3, amount=24
   msg_int(BotClient_Valve_AmmoPickup, bi, 3);   // state 0: ammo index
   msg_int(BotClient_Valve_AmmoPickup, bi, 24);  // state 1: amount

   ASSERT_INT(bots[bi].m_rgAmmo[3], 24);
   ASSERT_INT(bots[bi].current_weapon.iAmmo1, 24);

   PASS();
   return 0;
}

static int test_AmmoPickup_adds_to_existing(void)
{
   TEST("AmmoPickup: adds to existing ammo, not replaces");
   mock_reset();
   BotClient_MessageBegin();

   int bi = 0;
   edict_t *bot_edict = mock_alloc_edict();
   bots[bi].pEdict = bot_edict;

   bots[bi].current_weapon.iId = VALVE_WEAPON_SHOTGUN;
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1 = 3;
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo2 = -1;

   // Bot already has 10 shells
   bots[bi].m_rgAmmo[3] = 10;

   // Pick up 8 more shells
   msg_int(BotClient_Valve_AmmoPickup, bi, 3);   // ammo index
   msg_int(BotClient_Valve_AmmoPickup, bi, 8);   // amount picked up

   // Should be 10 + 8 = 18, not just 8
   ASSERT_INT(bots[bi].m_rgAmmo[3], 18);
   ASSERT_INT(bots[bi].current_weapon.iAmmo1, 18);

   // items are counted from three messages
   bots[bi].need_to_initialize = TRUE;
   BotClient_MessageBegin();
   msg_int(BotClient_Valve_AmmoPickup, bi, 3);
   msg_int(BotClient_Valve_AmmoPickup, bi, 8);
   ASSERT_INT(bots[bi].stats.items, 1);
   gpGlobals->time += 1;
   msg_int(BotClient_Valve_WeaponPickup, bi, VALVE_WEAPON_SHOTGUN);
   ASSERT_INT(bots[bi].stats.items, 2);
   gpGlobals->time += 1;
   msg_str(BotClient_Valve_ItemPickup, bi, "item_healthkit");
   ASSERT_INT(bots[bi].stats.items, 3);

   PASS();
   return 0;
}

// ============================================================
// ItemPickup tests
// ============================================================

static int test_ItemPickup_longjump(void)
{
   TEST("ItemPickup: item_longjump sets b_longjump");
   mock_reset();
   BotClient_MessageBegin();

   int bi = 0;
   edict_t *bot_edict = mock_alloc_edict();
   bots[bi].pEdict = bot_edict;
   bots[bi].b_longjump = FALSE;

   msg_str(BotClient_Valve_ItemPickup, bi, "item_longjump");

   ASSERT_INT(bots[bi].b_longjump, TRUE);
   ASSERT_TRUE(bots[bi].f_combat_longjump > 0.0f);

   PASS();
   return 0;
}

static int test_ItemPickup_other(void)
{
   TEST("ItemPickup: non-longjump item does nothing");
   mock_reset();
   BotClient_MessageBegin();

   int bi = 0;
   edict_t *bot_edict = mock_alloc_edict();
   bots[bi].pEdict = bot_edict;
   bots[bi].b_longjump = FALSE;

   msg_str(BotClient_Valve_ItemPickup, bi, "item_battery");

   ASSERT_INT(bots[bi].b_longjump, FALSE);

   PASS();
   return 0;
}

// ============================================================
// Damage tests
// ============================================================

static int test_Damage_from_enemy(void)
{
   TEST("Damage: non-ignore damage sets f_last_time_attacked");
   mock_reset();
   BotClient_MessageBegin();

   int bi = 0;
   edict_t *bot_edict = mock_alloc_edict();
   bots[bi].pEdict = bot_edict;
   bots[bi].pBotEnemy = NULL;
   bots[bi].f_last_time_attacked = 0.0f;

   gpGlobals->time = 25.0f;

   // Damage message: armor=0, damage_taken=10, damage_bits=0 (bullet),
   // damage_origin = (100, 200, 300)
   int armor = 0, taken = 10, bits = 0;
   float ox = 100.0f, oy = 200.0f, oz = 300.0f;

   msg_int(BotClient_Valve_Damage, bi, armor);  // state 0
   msg_int(BotClient_Valve_Damage, bi, taken);   // state 1
   msg_int(BotClient_Valve_Damage, bi, bits);    // state 2
   msg_float(BotClient_Valve_Damage, bi, ox);    // state 3
   msg_float(BotClient_Valve_Damage, bi, oy);    // state 4
   msg_float(BotClient_Valve_Damage, bi, oz);    // state 5

   ASSERT_FLOAT_NEAR(bots[bi].f_last_time_attacked, 25.0f, 0.01f);

   PASS();
   return 0;
}

static int test_Damage_ignored_type(void)
{
   TEST("Damage: DMG_CRUSH is ignored");
   mock_reset();
   BotClient_MessageBegin();

   int bi = 0;
   edict_t *bot_edict = mock_alloc_edict();
   bots[bi].pEdict = bot_edict;
   bots[bi].pBotEnemy = NULL;
   bots[bi].f_last_time_attacked = 0.0f;

   gpGlobals->time = 25.0f;

   int armor = 0, taken = 10, bits = (1 << 0); // DMG_CRUSH
   float ox = 100.0f, oy = 200.0f, oz = 300.0f;

   msg_int(BotClient_Valve_Damage, bi, armor);
   msg_int(BotClient_Valve_Damage, bi, taken);
   msg_int(BotClient_Valve_Damage, bi, bits);
   msg_float(BotClient_Valve_Damage, bi, ox);
   msg_float(BotClient_Valve_Damage, bi, oy);
   msg_float(BotClient_Valve_Damage, bi, oz);

   // Should NOT update f_last_time_attacked (damage type is ignored)
   ASSERT_FLOAT_NEAR(bots[bi].f_last_time_attacked, 0.0f, 0.01f);

   PASS();
   return 0;
}

static int test_Damage_zero_both(void)
{
   TEST("Damage: zero armor and zero taken -> no update");
   mock_reset();
   BotClient_MessageBegin();

   int bi = 0;
   edict_t *bot_edict = mock_alloc_edict();
   bots[bi].pEdict = bot_edict;
   bots[bi].pBotEnemy = NULL;
   bots[bi].f_last_time_attacked = 0.0f;

   gpGlobals->time = 25.0f;

   int armor = 0, taken = 0, bits = 0;
   float ox = 100.0f, oy = 200.0f, oz = 300.0f;

   msg_int(BotClient_Valve_Damage, bi, armor);
   msg_int(BotClient_Valve_Damage, bi, taken);
   msg_int(BotClient_Valve_Damage, bi, bits);
   msg_float(BotClient_Valve_Damage, bi, ox);
   msg_float(BotClient_Valve_Damage, bi, oy);
   msg_float(BotClient_Valve_Damage, bi, oz);

   // Both 0 -> no update
   ASSERT_FLOAT_NEAR(bots[bi].f_last_time_attacked, 0.0f, 0.01f);

   PASS();
   return 0;
}

// ============================================================
// DeathMsg tests
// ============================================================

static int test_DeathMsg_bot_killed(void)
{
   TEST("DeathMsg: bot killed by player -> stores killer_edict");
   mock_reset();
   BotClient_MessageBegin();
   InitWeaponSelect(SUBMOD_HLDM);

   // Setup: bot at index 2, killer at index 1
   int bi = 2;
   edict_t *bot_edict = mock_alloc_edict();  // index 1 - killer
   edict_t *victim_edict = mock_alloc_edict();  // index 2 - victim bot

   bots[bi].is_used = TRUE;
   bots[bi].pEdict = victim_edict;
   bots[bi].killer_edict = NULL;

   int killer_idx = 1;
   int victim_idx = 2;

   msg_int(BotClient_Valve_DeathMsg, bi, killer_idx);  // state 0: killer index
   msg_int(BotClient_Valve_DeathMsg, bi, victim_idx);  // state 1: victim index
   msg_str(BotClient_Valve_DeathMsg, bi, "weapon_shotgun"); // state 2: weapon name (ignored as char*)

   // Victim bot should have killer_edict set
   ASSERT_TRUE(bots[bi].killer_edict == bot_edict);

   PASS();
   return 0;
}

static int test_DeathMsg_bot_suicide(void)
{
   TEST("DeathMsg: bot suicide -> killer_edict = NULL");
   mock_reset();
   BotClient_MessageBegin();
   InitWeaponSelect(SUBMOD_HLDM);

   int bi = 1;
   edict_t *bot_edict = mock_alloc_edict();  // index 1 - both killer and victim

   bots[bi].is_used = TRUE;
   bots[bi].pEdict = bot_edict;
   bots[bi].killer_edict = (edict_t *)0xDEAD;  // set to non-null

   // Same killer and victim index = suicide
   msg_int(BotClient_Valve_DeathMsg, bi, 1);  // killer = 1
   msg_int(BotClient_Valve_DeathMsg, bi, 1);  // victim = 1
   msg_str(BotClient_Valve_DeathMsg, bi, "world");

   ASSERT_PTR_NULL(bots[bi].killer_edict);

   PASS();
   return 0;
}

static int test_DeathMsg_world_kill(void)
{
   TEST("DeathMsg: killed by world (index 0) -> killer_edict = NULL");
   mock_reset();
   BotClient_MessageBegin();
   InitWeaponSelect(SUBMOD_HLDM);

   int bi = 1;
   edict_t *bot_edict = mock_alloc_edict();  // index 1

   bots[bi].is_used = TRUE;
   bots[bi].pEdict = bot_edict;
   bots[bi].killer_edict = (edict_t *)0xDEAD;

   msg_int(BotClient_Valve_DeathMsg, bi, 0);  // killer = world
   msg_int(BotClient_Valve_DeathMsg, bi, 1);  // victim = bot
   msg_str(BotClient_Valve_DeathMsg, bi, "world");

   ASSERT_PTR_NULL(bots[bi].killer_edict);

   PASS();
   return 0;
}

// ============================================================
// ScreenFade tests
// ============================================================

static int test_ScreenFade_sets_blinded_time(void)
{
   TEST("ScreenFade: sets blinded_time from duration+hold");
   mock_reset();
   BotClient_MessageBegin();

   int bi = 0;
   edict_t *bot_edict = mock_alloc_edict();
   bots[bi].pEdict = bot_edict;
   bots[bi].blinded_time = 0.0f;

   gpGlobals->time = 10.0f;

   // ScreenFade message:
   // state 0: duration (in 1/4096 sec units)
   // state 1: hold_time
   // state 2: fade_flags
   // states 3-5: RGBA (just increments state)
   // state 6: final -> compute blinded_time
   int duration = 4096 * 4;  // 4 seconds
   int hold_time = 4096 * 2; // 2 seconds
   int fade_flags = 0;
   int r = 255, g = 255, b = 255;
   // Dummy value for state 6
   int a = 200;

   msg_int(BotClient_Valve_ScreenFade, bi, duration);    // state 0
   msg_int(BotClient_Valve_ScreenFade, bi, hold_time);   // state 1
   msg_int(BotClient_Valve_ScreenFade, bi, fade_flags);  // state 2
   msg_int(BotClient_Valve_ScreenFade, bi, r);           // state 3
   msg_int(BotClient_Valve_ScreenFade, bi, g);           // state 4
   msg_int(BotClient_Valve_ScreenFade, bi, b);           // state 5
   msg_int(BotClient_Valve_ScreenFade, bi, a);           // state 6

   // length = (duration + hold_time) / 4096 = (16384 + 8192) / 4096 = 6
   // blinded_time = gpGlobals->time + length - 2.0 = 10 + 6 - 2 = 14
   ASSERT_FLOAT_NEAR(bots[bi].blinded_time, 14.0f, 0.01f);

   PASS();
   return 0;
}

static int test_ScreenFade_sub_second_not_truncated(void)
{
   TEST("ScreenFade: sub-second duration not truncated to zero");
   mock_reset();
   BotClient_MessageBegin();

   int bi = 0;
   edict_t *bot_edict = mock_alloc_edict();
   bots[bi].pEdict = bot_edict;
   bots[bi].blinded_time = 0.0f;

   gpGlobals->time = 10.0f;

   // 0.5s duration + 0.25s hold = 0.75s total
   int duration = 2048;  // 0.5 sec in 1/4096 units
   int hold_time = 1024; // 0.25 sec
   int fade_flags = 0;
   int r = 255, g = 255, b = 255, a = 200;

   msg_int(BotClient_Valve_ScreenFade, bi, duration);
   msg_int(BotClient_Valve_ScreenFade, bi, hold_time);
   msg_int(BotClient_Valve_ScreenFade, bi, fade_flags);
   msg_int(BotClient_Valve_ScreenFade, bi, r);
   msg_int(BotClient_Valve_ScreenFade, bi, g);
   msg_int(BotClient_Valve_ScreenFade, bi, b);
   msg_int(BotClient_Valve_ScreenFade, bi, a);

   // length = (2048 + 1024) / 4096.0 = 0.75
   // blinded_time = 10 + 0.75 - 2.0 = 8.75
   // With int truncation bug: length = 0, blinded_time = 10 + 0 - 2 = 8.0
   ASSERT_FLOAT_NEAR(bots[bi].blinded_time, 8.75f, 0.01f);

   PASS();
   return 0;
}

static int test_ScreenFade_faint(void)
{
   TEST("ScreenFade: faint fade does not blind, and ends blindness");
   mock_reset();

   bots[0].pEdict = mock_alloc_edict();
   gpGlobals->time = 10.0f;

   send_ScreenFade(0, 8.0f, 4.0f, FFADE_OUT, 60);
   ASSERT_TRUE(bots[0].blinded_time <= gpGlobals->time);

   // overcharged gauss
   send_ScreenFade(0, 2.0f, 0.5f, FFADE_IN, 128);
   ASSERT_FLOAT_NEAR(bots[0].blinded_time, 10.5f, 0.01f);

   // client shows only the latest fade
   send_ScreenFade(0, 8.0f, 4.0f, FFADE_OUT, 255);
   ASSERT_FLOAT_NEAR(bots[0].blinded_time, 20.0f, 0.01f);
   send_ScreenFade(0, 8.0f, 4.0f, FFADE_OUT, 60);
   ASSERT_TRUE(bots[0].blinded_time <= gpGlobals->time);

   PASS();
   return 0;
}

static int test_ScreenFade_long_fade_in(void)
{
   TEST("ScreenFade: long fade-in blinds for half of the fade");
   mock_reset();

   bots[0].pEdict = mock_alloc_edict();
   gpGlobals->time = 10.0f;

   send_ScreenFade(0, 12.0f, 1.0f, FFADE_IN, 255);
   ASSERT_FLOAT_NEAR(bots[0].blinded_time, 17.0f, 0.01f);
   send_ScreenFade(0, 12.0f, 1.0f, FFADE_OUT, 255);
   ASSERT_FLOAT_NEAR(bots[0].blinded_time, 21.0f, 0.01f);

   PASS();
   return 0;
}

static int test_ScreenFade_stayout(void)
{
   const int flags[] = {
      FFADE_STAYOUT, FFADE_OUT | FFADE_STAYOUT, FFADE_MODULATE | FFADE_STAYOUT, FFADE_OUT | FFADE_MODULATE | FFADE_STAYOUT
   };
   const float times[][2] = { { 0, 0 }, { 2.0f, 0 }, { 0.5f, 0.5f }, { 12.0f, 3.0f } };

   TEST("ScreenFade: stay-out blinds until the next fade");
   mock_reset();

   bots[0].pEdict = mock_alloc_edict();

   for (int i = 0; i < 4; i++)
   {
      for (int k = 0; k < 4; k++)
      {
         gpGlobals->time = 10.0f;
         send_ScreenFade(0, times[k][0], times[k][1], flags[i], 255);
         gpGlobals->time = 100000.0f;
         ASSERT_TRUE(bots[0].blinded_time > gpGlobals->time);

         // each kind of fade that ends it
         if (k == 0)
            send_ScreenFade(0, 1.0f, 0, FFADE_IN, 255);
         else if (k == 1)
            send_ScreenFade(0, 0, 0, FFADE_IN, 0);
         else if (k == 2)
            send_ScreenFade(0, times[k][0], times[k][1], flags[i], 127);
         else
            send_ScreenFade(0, 0, 0, FFADE_OUT, 255);
         ASSERT_TRUE(bots[0].blinded_time <= gpGlobals->time);
      }
   }

   // fade with an end replaces the one without
   gpGlobals->time = 10.0f;
   send_ScreenFade(0, 1.0f, 0, FFADE_OUT | FFADE_STAYOUT, 255);
   send_ScreenFade(0, 8.0f, 4.0f, FFADE_OUT, 255);
   ASSERT_FLOAT_NEAR(bots[0].blinded_time, 20.0f, 0.01f);

   PASS();
   return 0;
}

// ============================================================
// main
// ============================================================

int main(void)
{
   int fail = 0;

   printf("test_bot_client:\n");

   fail |= test_WeaponList_basic();
   fail |= test_WeaponList_multiple();
   fail |= test_WeaponList_bad_index();
   fail |= test_message_length_is_not_trusted();
   fail |= test_CurrentWeapon_active();
   fail |= test_CurrentWeapon_inactive();
   fail |= test_CurrentWeapon_bad_id();
   fail |= test_CurrentWeapon_not_selectable();
   fail |= test_AmmoX_updates_reserve();
   fail |= test_ammo_bad_index();
   fail |= test_AmmoPickup_updates();
   fail |= test_AmmoPickup_adds_to_existing();
   fail |= test_ItemPickup_longjump();
   fail |= test_ItemPickup_other();
   fail |= test_Damage_from_enemy();
   fail |= test_Damage_ignored_type();
   fail |= test_Damage_zero_both();
   fail |= test_DeathMsg_bot_killed();
   fail |= test_DeathMsg_bot_suicide();
   fail |= test_DeathMsg_world_kill();
   fail |= test_ScreenFade_sets_blinded_time();
   fail |= test_ScreenFade_sub_second_not_truncated();
   fail |= test_ScreenFade_faint();
   fail |= test_ScreenFade_long_fade_in();
   fail |= test_ScreenFade_stayout();

   printf("\n%d/%d tests passed\n", tests_passed, tests_run);
   return fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
