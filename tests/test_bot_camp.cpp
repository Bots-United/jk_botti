//
// JK_Botti - tests for bot_camp.cpp
//
// test_bot_camp.cpp
//

#include <math.h>

#include "../bot_camp.cpp"

#include "engine_mock.h"
#include "box_world.h"
#include "test_common.h"

extern int submod_weaponflag;

static float route_distance = 500;
static int random_goal = -1;
static char selected_weapon[64];

float WaypointDistanceFromTo(int, int) { return route_distance; }

int WaypointFindRandomGoal(int *out_indexes, int, edict_t *, int flags, int itemflags, int *)
{
   if (random_goal == -1 || flags != W_FL_WEAPON || itemflags != (W_IFL_GAUSS | W_IFL_EGON))
      return 0;
   out_indexes[0] = random_goal;
   return 1;
}

void FakeClientCommand(edict_t *, const char *arg1, const char *, const char *)
{
   snprintf(selected_weapon, sizeof(selected_weapon), "%s", arg1);
}

static int water_contents(const float *) { return CONTENTS_WATER; }

// ============================================================
// Corridor of 2700 units with waypoints 0-9, and closed room next to it with waypoints 10 and 11
// ============================================================

static bot_t &setup_corridor(void)
{
   mock_reset();
   box_world_reset();
   CampSpotsReset();

   add_box(-200, -200, -64, 2900, 1000, 0);
   add_box(-200, 200, 0, 2900, 220, 300);

   num_waypoints = 12;
   memset(waypoints, 0, sizeof(waypoints[0]) * 12);
   for (int i = 0; i < 10; i++)
      waypoints[i].origin = Vector(i * 300, 0, 36);
   waypoints[10].origin = Vector(0, 600, 36);
   waypoints[11].origin = Vector(400, 600, 36);

   route_distance = 500;
   random_goal = -1;
   selected_weapon[0] = 0;
   gpGlobals->time = 100;

   submod_id = SUBMOD_HLDM;
   InitWeaponSelect(submod_id);
   weapon_defs[VALVE_WEAPON_CROSSBOW].iAmmo1 = 4;

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].snipe_frequency = 100;
      skill_settings[i].snipe_time = 30;
      skill_settings[i].camp_frequency = 100;
      skill_settings[i].camp_time = 10;
   }

   memset(bots, 0, sizeof(bots));
   edict_t *e = mock_alloc_edict();
   bot_t &bot = bots[0];
   bot.pEdict = e;
   bot.is_used = TRUE;
   bot.b_on_ground = TRUE;
   bot.weapon_skill = 1;
   bot.f_max_speed = 300;
   bot.camp_waypoint = -1;
   bot.waypoint_goal = -1;
   bot.curr_waypoint_index = 5;
   bot.m_rgAmmo[4] = 20;
   e->v.weapons = 1u << VALVE_WEAPON_CROSSBOW;
   e->v.health = 100;
   e->v.view_ofs = Vector(0, 0, 28);
   e->v.origin = waypoints[5].origin;

   return bot;
}

static void find_spots(void)
{
   for (int i = 0; i < num_waypoints; i++)
      CampSpotsThink(UTIL_GetSecs() + 10);
}

static bot_t &setup_camping(int type, int waypoint)
{
   bot_t &bot = setup_corridor();
   find_spots();
   bot.wpt_goal_type = type;
   bot.waypoint_goal = waypoint;
   bot.v_camp_watch = waypoints[4].origin;
   bot.pEdict->v.origin = waypoints[waypoint].origin;
   BotStartCamping(bot);
   return bot;
}

static edict_t *add_enemy(bot_t &bot, float distance)
{
   edict_t *enemy = mock_alloc_edict();
   enemy->v.origin = bot.pEdict->v.origin + Vector(distance, 0, 0);
   bot.pBotEnemy = enemy;
   return enemy;
}

// ============================================================
// Spots
// ============================================================

static int test_spots_long_view(void)
{
   TEST("CampSpotsThink: ends of a long corridor are the best");
   setup_corridor();
   find_spots();

   ASSERT_TRUE(num_snipe_spots >= 2);
   ASSERT_INT(snipe_spots[0].waypoint + snipe_spots[1].waypoint, 9);
   ASSERT_TRUE(snipe_spots[0].waypoint == 0 || snipe_spots[0].waypoint == 9);
   for (int i = 0; i < num_snipe_spots; i++)
   {
      ASSERT_TRUE(snipe_spots[i].waypoint < 10);
      if (i > 0)
         ASSERT_TRUE(snipe_spots[i].score <= snipe_spots[i - 1].score);
   }
   ASSERT_INT(waypoint_exposure[0], 9);
   ASSERT_INT(waypoint_exposure[10], 1);

   // not again before reset
   num_snipe_spots = 0;
   find_spots();
   ASSERT_INT(num_snipe_spots, 0);

   PASS();
   return 0;
}

static int test_spots_bad_waypoints(void)
{
   TEST("CampSpotsThink: skips ladders, lifts and water");
   setup_corridor();
   waypoints[0].flags = W_FL_LADDER;
   waypoints[9].flags = W_FL_LIFT_END;
   waypoints[8].flags = W_FL_DELETED;
   CampSpotsThink(UTIL_GetSecs() + 10);
   for (int i = 0; i < num_snipe_spots; i++)
      ASSERT_TRUE(waypoints[snipe_spots[i].waypoint].flags == 0);

   setup_corridor();
   mock_point_contents_fn = water_contents;
   find_spots();
   ASSERT_INT(num_snipe_spots, 0);

   setup_corridor();
   num_waypoints = 1;
   find_spots();
   ASSERT_INT(num_snipe_spots, 0);

   PASS();
   return 0;
}

static int test_spots_list(void)
{
   TEST("CampAddSnipeSpot: best of the area and limited count");
   setup_corridor();

   CampAddSnipeSpot(0, 1);
   waypoints[1].origin = Vector(100, 0, 36);
   CampAddSnipeSpot(1, 0.5f);
   ASSERT_INT(num_snipe_spots, 1);
   ASSERT_INT(snipe_spots[0].waypoint, 0);
   CampAddSnipeSpot(1, 2);
   ASSERT_INT(num_snipe_spots, 1);
   ASSERT_INT(snipe_spots[0].waypoint, 1);

   // nothing is removed when a better one is near
   CampSpotsReset();
   waypoints[0].origin = Vector(0, 0, 36);
   waypoints[1].origin = Vector(400, 0, 36);
   waypoints[2].origin = Vector(200, 0, 36);
   CampAddSnipeSpot(0, 1);
   CampAddSnipeSpot(1, 2);
   CampAddSnipeSpot(2, 1.5f);
   ASSERT_INT(num_snipe_spots, 2);
   ASSERT_INT(snipe_spots[0].waypoint, 1);
   ASSERT_INT(snipe_spots[1].waypoint, 0);

   CampSpotsReset();
   for (int i = 0; i < MAX_SNIPE_SPOTS + 10; i++)
   {
      waypoints[i].origin = Vector(i * 400, 0, 36);
      CampAddSnipeSpot(i, i + 1);
   }
   ASSERT_INT(num_snipe_spots, MAX_SNIPE_SPOTS);
   ASSERT_INT(snipe_spots[0].waypoint, MAX_SNIPE_SPOTS + 9);
   waypoints[MAX_SNIPE_SPOTS + 10].origin = Vector(-1000, 0, 36);
   CampAddSnipeSpot(MAX_SNIPE_SPOTS + 10, 0.1f);
   ASSERT_INT(num_snipe_spots, MAX_SNIPE_SPOTS);
   ASSERT_TRUE(snipe_spots[MAX_SNIPE_SPOTS - 1].waypoint < MAX_SNIPE_SPOTS + 10);

   PASS();
   return 0;
}

// ============================================================
// Goals
// ============================================================

static int test_goal_snipe(void)
{
   TEST("BotFindCampGoal: goes to long view with crossbow");
   bot_t &bot = setup_corridor();

   CampSpotsThink(0);  // no time left
   ASSERT_INT(camp_next_waypoint, 0);
   ASSERT_FALSE(BotFindCampGoal(bot));  // spots not known yet
   find_spots();
   camp_next_waypoint = num_waypoints - 1;
   ASSERT_FALSE(BotFindCampGoal(bot));  // better ones can still be found
   camp_next_waypoint = num_waypoints;
   ASSERT_TRUE(BotFindCampGoal(bot));
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_SNIPE);
   ASSERT_TRUE(bot.waypoint_goal >= 0 && bot.waypoint_goal < 10);

   // other bots are in all places
   for (int i = 0; i < num_snipe_spots; i++)
   {
      bots[i + 1].is_used = TRUE;
      if (i & 1)
      {
         bots[i + 1].camp_type = WPT_GOAL_SNIPE;
         bots[i + 1].camp_waypoint = snipe_spots[i].waypoint;
      }
      else
      {
         bots[i + 1].wpt_goal_type = WPT_GOAL_SNIPE;
         bots[i + 1].waypoint_goal = snipe_spots[i].waypoint;
      }
   }
   ASSERT_FALSE(BotFindCampGoal(bot));

   PASS();
   return 0;
}

static int test_goal_snipe_deleted(void)
{
   TEST("BotFindCampGoal: deleted waypoint is not a sniping spot");
   bot_t &bot = setup_corridor();
   find_spots();
   ASSERT_TRUE(BotFindCampGoal(bot));
   for (int i = 0; i < num_snipe_spots; i++)
      waypoints[snipe_spots[i].waypoint].flags = W_FL_DELETED;
   ASSERT_FALSE(BotFindCampGoal(bot));
   PASS();
   return 0;
}

static int test_goal_conditions(void)
{
   TEST("BotFindCampGoal: skill, ammo, health, route and time");
   bot_t &bot = setup_corridor();
   find_spots();

   skill_settings[0].snipe_frequency = 0;
   ASSERT_FALSE(BotFindCampGoal(bot));
   skill_settings[0].snipe_frequency = 100;

   bot.m_rgAmmo[4] = 4;  // less than a spare clip
   ASSERT_FALSE(BotFindCampGoal(bot));
   bot.m_rgAmmo[4] = 5;
   ASSERT_TRUE(BotFindCampGoal(bot));
   weapon_defs[VALVE_WEAPON_CROSSBOW].iAmmo1 = -1;
   ASSERT_FALSE(BotFindCampGoal(bot));
   weapon_defs[VALVE_WEAPON_CROSSBOW].iAmmo1 = 4;

   bot.weapon_skill = 4;
   ASSERT_TRUE(BotFindCampGoal(bot));
   bot.weapon_skill = 5;
   ASSERT_FALSE(BotFindCampGoal(bot));
   bot.weapon_skill = 1;

   bot.pEdict->v.health = 50;
   ASSERT_FALSE(BotFindCampGoal(bot));
   bot.pEdict->v.health = 100;

   route_distance = 5000;
   ASSERT_FALSE(BotFindCampGoal(bot));
   route_distance = 500;

   bot.f_next_camp_time = gpGlobals->time + 1;
   ASSERT_FALSE(BotFindCampGoal(bot));
   bot.f_next_camp_time = 0;

   bot.b_in_water = TRUE;
   ASSERT_FALSE(BotFindCampGoal(bot));
   bot.b_in_water = FALSE;

   bot.curr_waypoint_index = -1;
   ASSERT_FALSE(BotFindCampGoal(bot));

   PASS();
   return 0;
}

static int test_goal_camp(void)
{
   TEST("BotFindCampGoal: some bots wait near strong weapon");
   bot_t &bot = setup_corridor();
   find_spots();
   bot.pEdict->v.weapons = 0;

   ASSERT_FALSE(BotFindCampGoal(bot));  // does not like camping
   bot.b_camper = TRUE;
   bot.b_has_enough_ammo_for_good_weapon = TRUE;
   ASSERT_FALSE(BotFindCampGoal(bot));  // no strong weapon

   random_goal = 4;

   // needs weapons first
   bot.b_only_has_weak_weapons = TRUE;
   ASSERT_FALSE(BotFindCampGoal(bot));
   bot.b_only_has_weak_weapons = FALSE;
   bot.b_has_enough_ammo_for_good_weapon = FALSE;
   ASSERT_FALSE(BotFindCampGoal(bot));
   bot.b_has_enough_ammo_for_good_weapon = TRUE;

   for (int i = 0; i < 20; i++)
   {
      ASSERT_TRUE(BotFindCampGoal(bot));
      ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_CAMP);
      ASSERT_TRUE(bot.waypoint_goal >= 2 && bot.waypoint_goal <= 6 && bot.waypoint_goal != 4);
      ASSERT_TRUE(bot.v_camp_watch == waypoints[4].origin);
   }

   skill_settings[0].camp_frequency = 0;
   ASSERT_FALSE(BotFindCampGoal(bot));

   PASS();
   return 0;
}

// ============================================================
// Staying in the place
// ============================================================

static int test_camp_arrive(void)
{
   TEST("BotCamp: walks to exact place, then stops and looks around");
   bot_t &bot = setup_camping(WPT_GOAL_SNIPE, 0);
   bot.pEdict->v.origin = Vector(80, 0, 36);

   ASSERT_TRUE(BotCamp(bot, FALSE));
   ASSERT_FALSE(BotIsHoldingCampPlace(bot));
   ASSERT_FLOAT_NEAR(fabs(bot.pEdict->v.ideal_yaw), 180.0f, 0.1f);
   ASSERT_FLOAT_NEAR(bot.f_move_speed, 290.0f, 0.1f);

   bot.pEdict->v.origin = Vector(10, 0, 36);
   ASSERT_TRUE(BotCamp(bot, FALSE));
   ASSERT_TRUE(BotIsHoldingCampPlace(bot));

   // satchel stays in hand for detonation
   bot.b_satchel_detonating = TRUE;
   bot.f_camp_look_time = 0;
   selected_weapon[0] = 0;
   ASSERT_TRUE(BotCamp(bot, FALSE));
   ASSERT_INT(selected_weapon[0], 0);
   ASSERT_TRUE(bot.f_camp_look_time > gpGlobals->time);
   bot.b_satchel_detonating = FALSE;

   for (int i = 0; i < 20; i++)
   {
      bot.f_camp_look_time = 0;
      ASSERT_TRUE(BotCamp(bot, FALSE));
   }
   ASSERT_FLOAT_NEAR(bot.pEdict->v.ideal_yaw, 0.0f, 0.1f);
   ASSERT_TRUE(bot.f_camp_look_time > gpGlobals->time);
   ASSERT_STR(selected_weapon, "weapon_crossbow");

   // ran past the place or fell
   bot_t &missed = setup_camping(WPT_GOAL_SNIPE, 0);
   missed.pEdict->v.origin = Vector(210, 0, 36);
   ASSERT_FALSE(BotCamp(missed, FALSE));
   setup_camping(WPT_GOAL_SNIPE, 0);
   missed.pEdict->v.origin = Vector(0, 0, -100);
   ASSERT_FALSE(BotCamp(missed, FALSE));
   ASSERT_FALSE(BotIsCamping(missed));

   // cannot get closer
   bot_t &late = setup_camping(WPT_GOAL_SNIPE, 0);
   late.pEdict->v.origin = Vector(80, 0, 36);
   gpGlobals->time += CAMP_ARRIVE_TIME;
   ASSERT_TRUE(BotCamp(late, FALSE));
   ASSERT_TRUE(BotIsHoldingCampPlace(late));

   PASS();
   return 0;
}

static int test_camp_watch_weapon(void)
{
   TEST("BotCamp: looks towards the weapon");
   bot_t &bot = setup_camping(WPT_GOAL_CAMP, 2);

   BotCamp(bot, FALSE);
   int weapon_count = 0;
   for (int i = 0; i < 50; i++)
   {
      bot.f_camp_look_time = 0;
      ASSERT_TRUE(BotCamp(bot, FALSE));
      weapon_count += fabs(bot.pEdict->v.ideal_yaw) < 0.1f;
   }
   ASSERT_TRUE(weapon_count > 10);
   ASSERT_INT(selected_weapon[0], 0);

   // nothing to see
   bot_t &blind = setup_camping(WPT_GOAL_SNIPE, 0);
   blind.b_camp_in_place = TRUE;
   blind.pEdict->v.ideal_yaw = 77;
   add_box(20, -200, 0, 30, 200, 300);
   ASSERT_TRUE(BotCamp(blind, FALSE));
   ASSERT_FLOAT(blind.pEdict->v.ideal_yaw, 77.0f);

   PASS();
   return 0;
}

static int test_camp_leave(void)
{
   TEST("BotCamp: leaves when place is not good anymore");

   enum { TIME, HEALTH, AMMO, CLOSE, ATTACKED, GRENADE, PUSHED, WATER, NO_WAYPOINT, DELETED, NUM_REASONS };

   for (int reason = 0; reason < NUM_REASONS; reason++)
   {
      bot_t &bot = setup_camping(WPT_GOAL_SNIPE, 0);
      BotCamp(bot, FALSE);
      ASSERT_TRUE(BotCamp(bot, FALSE));
      add_enemy(bot, 2000);
      ASSERT_TRUE(BotCamp(bot, TRUE));  // shoots from the place
      bot.pBotEnemy = NULL;
      bot.m_rgAmmo[4] = 1;
      ASSERT_TRUE(BotCamp(bot, FALSE));

      switch (reason)
      {
      case TIME: gpGlobals->time += 30; break;
      case HEALTH: bot.pEdict->v.health = 60; break;
      case AMMO: bot.m_rgAmmo[4] = 0; break;
      case CLOSE: add_enemy(bot, 550); break;
      case ATTACKED: bot.f_last_time_attacked = gpGlobals->time; break;
      case GRENADE: bot.f_grenade_found_time = gpGlobals->time; break;
      case PUSHED: bot.pEdict->v.origin.x += 120; break;
      case WATER: bot.b_in_water = TRUE; break;
      case NO_WAYPOINT: num_waypoints = 0; break;
      case DELETED: waypoints[0].flags = W_FL_DELETED; break;
      }

      ASSERT_FALSE(BotCamp(bot, FALSE));
      ASSERT_FALSE(BotIsCamping(bot));
      ASSERT_TRUE(bot.f_next_camp_time > gpGlobals->time + 10);
      ASSERT_INT(bot.camp_waypoint, 0);
      ASSERT_FALSE(BotCampSpotIsFree(bot, 0));  // not the same place next time
      ASSERT_FALSE(BotCamp(bot, FALSE));
   }

   PASS();
   return 0;
}

static int test_camp_leave_skill(void)
{
   TEST("BotCamp: less skilled bot leaves later");
   bot_t &bot = setup_camping(WPT_GOAL_CAMP, 2);
   bot.bot_skill = 4;
   bot.pEdict->v.health = 40;
   bot.f_last_time_attacked = gpGlobals->time;
   BotCamp(bot, FALSE);
   ASSERT_TRUE(BotCamp(bot, FALSE));
   add_enemy(bot, 400);
   ASSERT_TRUE(BotCamp(bot, FALSE));

   // attacks from the place near weapon
   ASSERT_FALSE(BotCamp(bot, TRUE));
   PASS();

   TEST("BotCamp: weak bot does not camp");
   for (int i = 0; i < 2; i++)
   {
      bot_t &weak = setup_camping(WPT_GOAL_CAMP, 2);
      weak.bot_skill = 4;
      weak.pEdict->v.health = 40;
      BotCamp(weak, FALSE);
      ASSERT_TRUE(BotCamp(weak, FALSE));
      weak.b_low_health = (i == 1);
      ASSERT_INT(BotCamp(weak, FALSE), i == 0);
   }

   PASS();
   return 0;
}

static int test_sniping_weapon(void)
{
   TEST("BotSnipingWeaponIndex: only when sniping");
   bot_t &bot = setup_camping(WPT_GOAL_SNIPE, 0);
   int index = BotSnipingWeaponIndex(bot);
   ASSERT_TRUE(index >= 0);
   ASSERT_INT(weapon_select[index].iId, VALVE_WEAPON_CROSSBOW);
   bot.camp_type = WPT_GOAL_CAMP;
   ASSERT_INT(BotSnipingWeaponIndex(bot), -1);
   bot.camp_type = WPT_GOAL_NONE;
   ASSERT_INT(BotSnipingWeaponIndex(bot), -1);

   PASS();
   return 0;
}

static int test_sniper_weapons_same_skill(void)
{
   TEST("BotFindSniperWeapon: crossbow and sniper rifle for same levels");
   bot_t &bot = setup_corridor();
   const int weapons[] = { VALVE_WEAPON_CROSSBOW, GEARBOX_WEAPON_SNIPERRIFLE };

   submod_id = SUBMOD_OP4;
   submod_weaponflag = WEAPON_SUBMOD_OP4;
   InitWeaponSelect(submod_id);
   weapon_defs[GEARBOX_WEAPON_SNIPERRIFLE].iAmmo1 = 4;

   for (int i = 0; i < 2; i++)
   {
      bot.pEdict->v.weapons = 1u << weapons[i];
      for (int level = 1; level <= 5; level++)
      {
         bot.weapon_skill = level;
         int index = BotFindSniperWeapon(bot);
         ASSERT_TRUE((index != -1) == (level <= 4));
         if (index != -1)
            ASSERT_INT(weapon_select[index].iId, weapons[i]);
      }
   }

   // empty weapon that has no limit for low ammo
   submod_id = SUBMOD_ARENA;
   submod_weaponflag = WEAPON_SUBMOD_ARENA;
   InitWeaponSelect(submod_id);
   bot.pEdict->v.weapons = 1u << ARENA_WEAPON_BURSTRIFLE;
   bot.weapon_skill = 1;
   weapon_defs[ARENA_WEAPON_BURSTRIFLE].iAmmo1 = 4;
   bot.m_rgAmmo[4] = 1;
   ASSERT_TRUE(BotFindSniperWeapon(bot) != -1);
   bot.m_rgAmmo[4] = 0;
   ASSERT_INT(BotFindSniperWeapon(bot), -1);

   submod_id = SUBMOD_HLDM;
   submod_weaponflag = WEAPON_SUBMOD_HLDM;

   PASS();
   return 0;
}

int main(void)
{
   int fail = 0;

   printf("=== bot_camp.cpp tests ===\n\n");

   fail |= test_spots_long_view();
   fail |= test_spots_bad_waypoints();
   fail |= test_spots_list();

   fail |= test_goal_snipe();
   fail |= test_goal_snipe_deleted();
   fail |= test_goal_conditions();
   fail |= test_goal_camp();
   fail |= test_sniper_weapons_same_skill();

   fail |= test_camp_arrive();
   fail |= test_camp_watch_weapon();
   fail |= test_camp_leave();
   fail |= test_camp_leave_skill();
   fail |= test_sniping_weapon();

   printf("\n%d/%d tests passed\n", tests_passed, tests_run);
   return fail;
}
