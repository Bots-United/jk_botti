//
// JK_Botti - simple player physics and game rules for scenario tests
//
// Moves players in box_world.h with speeds and buttons that bots give to pfnRunPlayerMove. Follows
// pm_shared.c of the game where it matters for bots: friction, air control, ducking, long jump, steps
// and ladders. No water.
//

#ifndef PLAYER_SIM_H
#define PLAYER_SIM_H

#include "box_world.h"

#define SIM_GRAVITY        800.0f
#define SIM_MAX_PLAYERS    2       // entities 1 and 2
#define SIM_BOT            1
#define SIM_ENEMY          2
#define SIM_RESPAWN_TIME   1.0f
#define SIM_AMMO           100
#define SIM_LIFT_SPEED     200.0f

typedef struct
{
   int old_buttons;
   float duck_start;       // >0 when going down
   float die_time;
   float next_shot;
   float gauss_start;      // >0 when charging
   float gauss_burn;       // last time charging took ammo
   int gauss_ammo_used;    // not told to player yet
   Vector v_spawn;
   int spawns;
   int shots;
   int hits;
   int mines;              // placed tripmines
} sim_player_t;

typedef struct
{
   edict_t *pEdict;        // NULL = no lift
   edict_t *pButton;
   int box;
   float travel;
   float wait_end;
   int uses;
} sim_lift_t;

static sim_player_t sim_players[SIM_MAX_PLAYERS + 1];
static sim_lift_t sim_lift;
static unsigned int sim_weapons;   // given on spawn
static qboolean sim_longjump;      // given on spawn
static float sim_frame_time = 1.0f / 30.0f;   // default of botthinkfps

static string_t sim_string(const char *text) { return (string_t)(long)text; }
static sim_player_t &sim_player(const edict_t *e) { return sim_players[e - &mock_edicts[0]]; }
static qboolean sim_is_player(const edict_t *e) { return e != NULL && e >= &mock_edicts[1] && e <= &mock_edicts[SIM_MAX_PLAYERS]; }

// ============================================================
// Traces
// ============================================================

static void sim_trace_box(const Vector &v1, const Vector &v2, const float *extent, edict_t *pent, TraceResult *ptr)
{
   Vector mins = pent->v.origin + pent->v.mins - Vector(extent), maxs = pent->v.origin + pent->v.maxs + Vector(extent);
   float enter = -1.0f, leave = 1.0f;
   int axis = 0;

   for (int i = 0; i < 3; i++)
   {
      float delta = v2[i] - v1[i];
      if (fabs(delta) < 0.001f)
      {
         if (v1[i] <= mins[i] || v1[i] >= maxs[i])
            return;
         continue;
      }
      float t1 = ((delta > 0 ? mins[i] : maxs[i]) - v1[i]) / delta;
      float t2 = ((delta > 0 ? maxs[i] : mins[i]) - v1[i]) / delta;
      if (t1 > enter) { enter = t1; axis = i; }
      leave = fminf(leave, t2);
   }

   if (ptr->fStartSolid || enter >= leave || leave <= 0.0f || enter >= ptr->flFraction)
      return;

   ptr->pHit = pent;

   if (enter < 0.0f)
   {
      ptr->fStartSolid = 1;
      ptr->flFraction = 0.0f;
      ptr->vecPlaneNormal = Vector(0, 0, 0);
      ptr->vecEndPos = v1;
      return;
   }

   // stop just before the surface, same as box_world_trace()
   ptr->flFraction = fmaxf(0.0f, enter - 0.03f / (v2 - v1).Length());
   ptr->vecPlaneNormal = Vector(0, 0, 0);
   ptr->vecPlaneNormal[axis] = (v2[axis] > v1[axis]) ? -1.0f : 1.0f;
   ptr->vecEndPos = v1 + (v2 - v1) * ptr->flFraction;
}

static void sim_trace(const float *v1, const float *v2, int fNoMonsters, int hullNumber, edict_t *pentToSkip, TraceResult *ptr)
{
   test_box_t solid_boxes[MAX_BOXES];

   // broken ones are not in the way
   memcpy(solid_boxes, boxes, sizeof(boxes));
   for (int i = 0; i < num_boxes; i++)
      if (box_edicts[i] != NULL && box_edicts[i]->v.solid == SOLID_NOT)
         boxes[i].mins[2] = boxes[i].maxs[2] = -99999.0f;

   box_world_trace(v1, v2, fNoMonsters, hullNumber, pentToSkip, ptr);

   memcpy(boxes, solid_boxes, sizeof(boxes));

   if (ptr->flFraction < 1.0f && ptr->pHit == NULL)
      ptr->pHit = &mock_edicts[0];

   if (fNoMonsters & 0xff)
      return;

   float side = (hullNumber == point_hull) ? 0.0f : 16.0f;
   float height = (hullNumber == human_hull) ? 36.0f : (hullNumber == head_hull) ? 18.0f : 0.0f;
   const float extent[3] = { side, side, height };

   for (int i = 1; i <= SIM_MAX_PLAYERS; i++)
      if (&mock_edicts[i] != pentToSkip && mock_edicts[i].v.solid == SOLID_SLIDEBOX)
         sim_trace_box(Vector(v1), Vector(v2), extent, &mock_edicts[i], ptr);
}

// ============================================================
// Life and death
// ============================================================

static void sim_set_hull(edict_t *e, qboolean ducked)
{
   e->v.mins = Vector(-16, -16, ducked ? -18 : -36);
   e->v.maxs = Vector(16, 16, ducked ? 18 : 36);
   e->v.size = e->v.maxs - e->v.mins;
   e->v.view_ofs = Vector(0, 0, ducked ? 12 : 28);
   if (ducked)
      e->v.flags |= FL_DUCKING;
   else
      e->v.flags &= ~FL_DUCKING;
}

static void sim_link(edict_t *e)
{
   e->v.absmin = e->v.origin + e->v.mins - Vector(1, 1, 1);
   e->v.absmax = e->v.origin + e->v.maxs + Vector(1, 1, 1);
}

static int sim_ammo_index(int weapon)
{
   return (weapon == VALVE_WEAPON_CROWBAR) ? -1 : weapon;
}

static void sim_select_weapon(bot_t &bot, int weapon)
{
   if (weapon != 0 && !(bot.pEdict->v.weapons & (1u << weapon)))
      return;

   // released without shooting
   if (bot.current_weapon.iId != weapon)
      sim_player(bot.pEdict).gauss_start = 0;

   bot.current_weapon.iId = weapon;
   bot.current_weapon.iClip = (weapon == VALVE_WEAPON_GAUSS || weapon == VALVE_WEAPON_TRIPMINE || weapon == 0) ? -1 : 10;
   bot.current_weapon.iAmmo1 = (weapon && sim_ammo_index(weapon) >= 0) ? bot.m_rgAmmo[sim_ammo_index(weapon)] : 0;
   bot.current_weapon.iAmmo2 = 0;
}

static void sim_spawn(edict_t *e)
{
   sim_player_t &player = sim_player(e);

   e->v.origin = player.v_spawn;
   e->v.velocity = Vector(0, 0, 0);
   e->v.health = 90;     // wants more
   e->v.armorvalue = 100;
   e->v.deadflag = DEAD_NO;
   e->v.solid = SOLID_SLIDEBOX;
   e->v.movetype = MOVETYPE_WALK;
   e->v.takedamage = DAMAGE_AIM;
   e->v.weapons = sim_weapons;
   e->v.flags &= ~FL_ONGROUND;
   e->v.groundentity = NULL;
   sim_set_hull(e, FALSE);
   sim_link(e);

   player.spawns++;
   player.duck_start = player.next_shot = player.gauss_start = 0;
   player.gauss_ammo_used = 0;

   if (e != &mock_edicts[SIM_BOT])
      return;

   bot_t &bot = bots[0];
   bot.b_longjump = sim_longjump;
   for (int i = 1; i < 32; i++)
      if ((sim_weapons & (1u << i)) && sim_ammo_index(i) >= 0)
         bot.m_rgAmmo[sim_ammo_index(i)] = SIM_AMMO;
   sim_select_weapon(bot, VALVE_WEAPON_MP5);
}

static void sim_kill(edict_t *e)
{
   e->v.health = 0;
   e->v.deadflag = DEAD_DEAD;
   e->v.solid = SOLID_NOT;
   e->v.weapons = 0;
   e->v.movetype = MOVETYPE_TOSS;
   sim_player(e).die_time = gpGlobals->time;
   sim_player(e).gauss_start = 0;
}

static void sim_damage(edict_t *pVictim, float damage)
{
   if (pVictim->v.deadflag != DEAD_NO)
      return;

   pVictim->v.health -= damage;
   if (pVictim == &mock_edicts[SIM_BOT])
      bots[0].f_last_time_attacked = gpGlobals->time;
   if (pVictim->v.health < 1)
      sim_kill(pVictim);
}

// ============================================================
// Movement
// ============================================================

static int sim_hull(const edict_t *e) { return (e->v.flags & FL_DUCKING) ? head_hull : human_hull; }

static void sim_trace_player(const edict_t *e, const Vector &v_from, const Vector &v_to, TraceResult &tr)
{
   sim_trace(v_from, v_to, dont_ignore_monsters, sim_hull(e), (edict_t *)e, &tr);
}

static qboolean sim_has_room(const edict_t *e, const Vector &v_origin, int hull, int fNoMonsters = ignore_monsters)
{
   TraceResult tr;
   sim_trace(v_origin, v_origin + Vector(0, 0, 0.01f), fNoMonsters, hull, (edict_t *)e, &tr);
   return !tr.fStartSolid;
}

static void sim_check_ground(edict_t *e)
{
   TraceResult tr;

   e->v.flags &= ~FL_ONGROUND;
   e->v.groundentity = NULL;

   if (e->v.velocity.z > 180.0f)
      return;

   sim_trace_player(e, e->v.origin, e->v.origin - Vector(0, 0, 2), tr);
   if (tr.fStartSolid || tr.flFraction >= 1.0f || tr.vecPlaneNormal.z < 0.7f)
      return;

   e->v.origin = tr.vecEndPos;
   e->v.flags |= FL_ONGROUND;
   e->v.groundentity = tr.pHit;
}

static void sim_duck(edict_t *e, int buttons)
{
   sim_player_t &player = sim_player(e);
   qboolean on_ground = (e->v.flags & FL_ONGROUND) != 0;

   if (buttons & IN_DUCK)
   {
      if (e->v.flags & FL_DUCKING)
         return;
      if (player.duck_start <= 0)
         player.duck_start = gpGlobals->time;
      if (on_ground && gpGlobals->time - player.duck_start < 0.4f)
         return;
      sim_set_hull(e, TRUE);
      if (on_ground)
         e->v.origin.z -= 18;
      return;
   }

   player.duck_start = 0;
   if (!(e->v.flags & FL_DUCKING))
      return;

   Vector v_origin = e->v.origin + Vector(0, 0, on_ground ? 18 : 0);
   if (sim_has_room(e, v_origin, human_hull))
   {
      sim_set_hull(e, FALSE);
      e->v.origin = v_origin;
   }
}

static void sim_accelerate(edict_t *e, const Vector &v_dir, float speed, float limit, float dt)
{
   float add = fminf(speed, limit) - DotProduct(e->v.velocity, v_dir);
   if (add > 0)
      e->v.velocity = e->v.velocity + v_dir * fminf(add, 10.0f * speed * dt);
}

static Vector sim_slide(const edict_t *e, Vector v_origin, Vector &v_velocity, float dt)
{
   for (int i = 0; i < 4 && dt > 0; i++)
   {
      TraceResult tr;
      sim_trace_player(e, v_origin, v_origin + v_velocity * dt, tr);
      if (tr.fStartSolid)
         break;
      v_origin = tr.vecEndPos;
      if (tr.flFraction >= 1.0f)
         break;
      dt -= dt * tr.flFraction;
      v_velocity = v_velocity - tr.vecPlaneNormal * DotProduct(v_velocity, tr.vecPlaneNormal);
   }
   return v_origin;
}

static void sim_walk_move(edict_t *e, float dt)
{
   Vector v_start = e->v.origin, v_low = e->v.velocity, v_high = e->v.velocity;
   Vector v_direct = sim_slide(e, v_start, v_low, dt);

   if (!(e->v.flags & FL_ONGROUND))
   {
      e->v.origin = v_direct;
      e->v.velocity = v_low;
      return;
   }

   // over a step when that gets farther
   TraceResult tr;
   sim_trace_player(e, v_start, v_start + Vector(0, 0, 18), tr);
   Vector v_over = sim_slide(e, tr.vecEndPos, v_high, dt);
   sim_trace_player(e, v_over, v_over - Vector(0, 0, 18), tr);
   v_over = tr.vecEndPos;

   qboolean over = tr.vecPlaneNormal.z > 0.7f && !tr.fStartSolid &&
      (v_over - v_start).Make2D().Length() > (v_direct - v_start).Make2D().Length() + 0.1f;
   e->v.origin = over ? v_over : v_direct;
   e->v.velocity = over ? v_high : v_low;
}

static edict_t *sim_find_ladder(const edict_t *e)
{
   edict_t *pLadder = NULL;
   Vector v_min = e->v.origin + e->v.mins, v_max = e->v.origin + e->v.maxs;

   while (!FNullEnt(pLadder = UTIL_FindEntityByClassname(pLadder, "func_ladder")))
      if (v_min.x < pLadder->v.absmax.x && v_max.x > pLadder->v.absmin.x && v_min.y < pLadder->v.absmax.y &&
          v_max.y > pLadder->v.absmin.y && v_min.z < pLadder->v.absmax.z && v_max.z > pLadder->v.absmin.z)
         return pLadder;

   return NULL;
}

static void sim_ladder_move(edict_t *e, edict_t *pLadder, const Vector &v_angles, int buttons, float dt)
{
   TraceResult tr;
   g_engfuncs.pfnTraceModel(e->v.origin, (pLadder->v.absmin + pLadder->v.absmax) * 0.5f, point_hull, pLadder, &tr);
   Vector v_normal = tr.vecPlaneNormal;

   e->v.movetype = MOVETYPE_FLY;

   if (buttons & IN_JUMP)
   {
      e->v.movetype = MOVETYPE_WALK;
      e->v.velocity = v_normal * 270.0f;
   }
   else
   {
      const float speed = (e->v.flags & FL_DUCKING) ? 200.0f * 0.333f : 200.0f;
      float forward = ((buttons & IN_FORWARD) ? speed : 0.0f) - ((buttons & IN_BACK) ? speed : 0.0f);
      float side = ((buttons & IN_MOVERIGHT) ? speed : 0.0f) - ((buttons & IN_MOVELEFT) ? speed : 0.0f);
      Vector v_move = UTIL_AnglesToForward(v_angles) * forward + UTIL_AnglesToRight(v_angles) * side;
      float away = DotProduct(v_move, v_normal);

      // moving towards the ladder goes up
      e->v.velocity = v_move - v_normal * away - Vector(0, 0, away);
      if ((e->v.flags & FL_ONGROUND) && away > 0)
         e->v.velocity = e->v.velocity + v_normal * 200.0f;
   }

   e->v.origin = sim_slide(e, e->v.origin, e->v.velocity, dt);
   sim_check_ground(e);
}

static void sim_ground_and_air_move(edict_t *e, const Vector &v_angles, float forwardmove, float sidemove, int buttons, float dt)
{
   sim_player_t &player = sim_player(e);
   const Vector v_yaw(0, v_angles.y, 0);
   Vector v_wish = UTIL_AnglesToForward(v_yaw) * forwardmove + UTIL_AnglesToRight(v_yaw) * sidemove;
   float speed = fminf(v_wish.Length(), CVAR_GET_FLOAT("sv_maxspeed"));
   Vector v_dir = (speed > 0) ? v_wish.Normalize() : Vector(0, 0, 0);

   if (e->v.flags & FL_DUCKING)
      speed *= 0.333f;

   if ((e->v.flags & FL_ONGROUND) && (buttons & IN_JUMP) && !(player.old_buttons & IN_JUMP))
   {
      if (sim_longjump && e == &mock_edicts[SIM_BOT] && (buttons & IN_DUCK) && !(e->v.flags & FL_DUCKING) &&
          e->v.velocity.Length() > 50)
      {
         // shorter when looking up or down
         e->v.velocity = UTIL_AnglesToForward(v_angles) * LONGJUMP_SPEED;
         e->v.velocity.z = LONGJUMP_UP_SPEED;
      }
      else
         e->v.velocity.z = JUMP_UP_SPEED;
      e->v.flags &= ~FL_ONGROUND;
   }

   if (e->v.flags & FL_ONGROUND)
   {
      float current = e->v.velocity.Make2D().Length();
      e->v.velocity.z = 0;
      if (current > 0.1f)
         e->v.velocity = e->v.velocity * (fmaxf(0, current - fmaxf(current, 100) * 4 * dt) / current);
      sim_accelerate(e, v_dir, speed, speed, dt);
   }
   else
   {
      e->v.velocity.z -= SIM_GRAVITY * dt * 0.5f;
      sim_accelerate(e, v_dir, speed, 30.0f, dt);
   }

   float fall_speed = -e->v.velocity.z;
   qboolean was_on_ground = (e->v.flags & FL_ONGROUND) != 0;

   sim_walk_move(e, dt);
   sim_check_ground(e);

   if (!(e->v.flags & FL_ONGROUND))
      e->v.velocity.z -= SIM_GRAVITY * dt * 0.5f;
   else
   {
      e->v.velocity.z = 0;
      if (!was_on_ground && fall_speed > 580.0f)
         sim_damage(e, (fall_speed - 580.0f) * 100.0f / (1024.0f - 580.0f));
   }
}

// ============================================================
// Weapons
// ============================================================

static void sim_place_tripmine(bot_t &bot)
{
   edict_t *e = bot.pEdict;
   TraceResult tr;

   UTIL_TraceLine(GetGunPosition(e), GetGunPosition(e) + UTIL_AnglesToForward(e->v.v_angle) * 128, dont_ignore_monsters, e, &tr);
   if (tr.flFraction >= 1.0f)
      return;

   edict_t *pMine = mock_alloc_edict();
   mock_set_classname(pMine, "monster_tripmine");
   pMine->v.owner = e;
   pMine->v.origin = tr.vecEndPos + tr.vecPlaneNormal * 8;
   pMine->v.angles = UTIL_VecToAngles(tr.vecPlaneNormal);
   sim_player(e).mines++;

   e->v.weapons &= ~(1u << VALVE_WEAPON_TRIPMINE);
   bot.m_rgAmmo[VALVE_WEAPON_TRIPMINE] = 0;
   sim_select_weapon(bot, 0);
}

static void sim_use_gauss_ammo(bot_t &bot)
{
   sim_player(bot.pEdict).gauss_ammo_used++;
}

// Game sends ammo counts when the next move starts, after bot has already decided it
static void sim_update_ammo(bot_t &bot)
{
   sim_player_t &player = sim_player(bot.pEdict);
   int &ammo = bot.m_rgAmmo[sim_ammo_index(VALVE_WEAPON_GAUSS)];

   ammo = MAX(0, ammo - player.gauss_ammo_used);
   if (player.gauss_ammo_used > 0 && bot.current_weapon.iId == VALVE_WEAPON_GAUSS)
      bot.current_weapon.iAmmo1 = ammo;
   player.gauss_ammo_used = 0;
}

static void sim_weapon(bot_t &bot, int buttons)
{
   edict_t *e = bot.pEdict;
   sim_player_t &player = sim_player(e);
   int weapon = bot.current_weapon.iId;

   // shot is released also when there is nothing left to charge
   qboolean has_ammo = bot.m_rgAmmo[sim_ammo_index(VALVE_WEAPON_GAUSS)] > player.gauss_ammo_used;

   if (weapon == VALVE_WEAPON_GAUSS && (buttons & IN_ATTACK2) && has_ammo)
   {
      const float charge_time = gpGlobals->time - player.gauss_start;

      if (player.gauss_start <= 0)
      {
         player.gauss_start = player.gauss_burn = gpGlobals->time;
         sim_use_gauss_ammo(bot);
      }
      else if (charge_time > 10.0f)
      {
         player.gauss_start = 0;
         sim_damage(e, 50);
      }
      else if (charge_time > 0.5f && charge_time < 1.5f && gpGlobals->time >= player.gauss_burn + 0.1f)
      {
         player.gauss_burn = gpGlobals->time;
         sim_use_gauss_ammo(bot);
      }
   }
   else if (player.gauss_start > 0)
   {
      float charge = fminf(gpGlobals->time - player.gauss_start, 1.5f);
      player.gauss_start = 0;
      player.shots++;
      player.next_shot = gpGlobals->time + 0.5f;
      e->v.velocity = e->v.velocity - UTIL_AnglesToForward(e->v.v_angle) * (1000.0f * charge / 1.5f);
      if (e->v.velocity.z > 0)
         e->v.flags &= ~FL_ONGROUND;
   }

   if (!(buttons & IN_ATTACK) || weapon == 0 || player.next_shot > gpGlobals->time)
      return;

   player.next_shot = gpGlobals->time + ((weapon == VALVE_WEAPON_TRIPMINE) ? 0.3f : 0.1f);

   if (weapon == VALVE_WEAPON_TRIPMINE)
   {
      sim_place_tripmine(bot);
      return;
   }

   const Vector v_start = GetGunPosition(e);
   const Vector v_end = v_start + UTIL_AnglesToForward(e->v.v_angle) * ((weapon == VALVE_WEAPON_CROWBAR) ? 32.0f : 8192.0f);
   TraceResult tr;
   UTIL_TraceLine(v_start, v_end, dont_ignore_monsters, e, &tr);

   if (weapon == VALVE_WEAPON_CROWBAR && tr.flFraction >= 1.0f)
      UTIL_TraceHull(v_start, v_end, dont_ignore_monsters, head_hull, e, &tr);

   player.shots++;
   if (sim_is_player(tr.pHit))
   {
      player.hits++;
      sim_damage(tr.pHit, 30);
   }
   else if (tr.pHit != NULL && tr.pHit->v.takedamage != DAMAGE_NO)
   {
      tr.pHit->v.health -= 10;
      if (tr.pHit->v.health <= 0)
      {
         tr.pHit->v.solid = SOLID_NOT;
         tr.pHit->v.takedamage = DAMAGE_NO;
      }
   }
}

// ============================================================
// Lift, teleports and items
// ============================================================

// Box from the lower level, button moves it up. Comes down by itself.
static void sim_add_lift(const Vector &v_min, const Vector &v_max, float travel, const Vector &v_button)
{
   edict_t *e = mock_alloc_edict();
   mock_set_classname(e, "func_door");
   e->v.targetname = sim_string("lift");
   e->v.solid = SOLID_BSP;
   e->v.speed = SIM_LIFT_SPEED;
   e->v.mins = e->v.absmin = v_min;
   e->v.maxs = e->v.absmax = v_max;
   e->v.size = v_max - v_min;

   box_edicts[num_boxes] = e;
   sim_lift.box = num_boxes;
   add_box(v_min.x, v_min.y, v_min.z, v_max.x, v_max.y, v_max.z);
   sim_lift.pEdict = e;
   sim_lift.travel = travel;

   e = mock_alloc_edict();
   mock_set_classname(e, "func_button");
   e->v.target = sim_string("lift");
   e->v.solid = SOLID_BSP;
   e->v.mins = e->v.absmin = v_button - Vector(8, 2, 8);
   e->v.maxs = e->v.absmax = v_button + Vector(8, 2, 8);
   e->v.size = e->v.maxs - e->v.mins;
   sim_lift.pButton = e;
}

static void sim_send_lift_up(void)
{
   if (sim_lift.pEdict->v.origin.z <= 0 && sim_lift.pEdict->v.velocity.z == 0)
      sim_lift.pEdict->v.velocity.z = SIM_LIFT_SPEED;
}

static void sim_use(edict_t *e)
{
   if (sim_lift.pEdict == NULL)
      return;

   Vector v_button = (sim_lift.pButton->v.absmin + sim_lift.pButton->v.absmax) * 0.5f;
   Vector v_los = v_button - GetGunPosition(e);

   if ((v_button - e->v.origin).Length() > 64 + 8 ||
       DotProduct(v_los.Normalize(), UTIL_AnglesToForward(e->v.v_angle)) < 0.7f)
      return;

   sim_lift.uses++;
   sim_send_lift_up();
}

static void sim_lift_think(void)
{
   edict_t *e = sim_lift.pEdict;
   if (e == NULL)
      return;

   if (e->v.velocity.z == 0)
   {
      if (e->v.origin.z > 0 && sim_lift.wait_end < gpGlobals->time)
         e->v.velocity.z = -SIM_LIFT_SPEED;
      return;
   }

   float height = fmaxf(0, fminf(sim_lift.travel, e->v.origin.z + e->v.velocity.z * sim_frame_time));
   Vector v_move(0, 0, height - e->v.origin.z);

   for (int i = 1; i <= SIM_MAX_PLAYERS; i++)
      if (mock_edicts[i].v.groundentity == e)
      {
         mock_edicts[i].v.origin = mock_edicts[i].v.origin + v_move;
         sim_link(&mock_edicts[i]);
      }

   e->v.origin.z = height;
   e->v.absmin = e->v.absmin + v_move;
   e->v.absmax = e->v.absmax + v_move;
   boxes[sim_lift.box].mins[2] += v_move.z;
   boxes[sim_lift.box].maxs[2] += v_move.z;

   if (height <= 0 || height >= sim_lift.travel)
   {
      e->v.velocity.z = 0;
      sim_lift.wait_end = gpGlobals->time + 2;
   }
}

static void sim_touch(edict_t *e)
{
   edict_t *pent = NULL;

   while (!FNullEnt(pent = UTIL_FindEntityByClassname(pent, "trigger_teleport")))
   {
      if (pent->v.absmin.x > e->v.absmax.x || pent->v.absmax.x < e->v.absmin.x || pent->v.absmin.y > e->v.absmax.y ||
          pent->v.absmax.y < e->v.absmin.y || pent->v.absmin.z > e->v.absmax.z || pent->v.absmax.z < e->v.absmin.z)
         continue;

      edict_t *pDest = UTIL_FindEntityByTargetname(NULL, STRING(pent->v.target));
      e->v.origin = pDest->v.origin + Vector(0, 0, 1 - e->v.mins.z);
      e->v.velocity = Vector(0, 0, 0);
      e->v.v_angle = e->v.angles = pDest->v.angles;
      e->v.flags &= ~FL_ONGROUND;
      e->v.groundentity = NULL;
      sim_link(e);
      break;
   }

   pent = NULL;
   while (!FNullEnt(pent = UTIL_FindEntityByClassname(pent, "item_healthkit")))
      if (!(pent->v.effects & EF_NODRAW) && (pent->v.origin - e->v.origin).Length() < 45 && e->v.health < 100)
      {
         pent->v.effects |= EF_NODRAW;
         e->v.health = 100;
      }
}

// ============================================================
// Engine functions
// ============================================================

// Moving lift can leave player partly inside of floor or wall, and rounding inside of other player.
static void sim_unstick(edict_t *e)
{
   int hull = (e->v.flags & FL_DUCKING) ? head_hull : human_hull;

   if (sim_has_room(e, e->v.origin, hull, dont_ignore_monsters))
      return;

   for (int i = 1; i <= 18; i++)
      for (int x = -1; x <= 1; x++)
         for (int y = -1; y <= 1; y++)
            for (int z = 0; z <= 1; z++)
               if (sim_has_room(e, e->v.origin + Vector(x, y, z) * i, hull, dont_ignore_monsters))
               {
                  e->v.origin = e->v.origin + Vector(x, y, z) * i;
                  return;
               }
}


static void sim_run_player_move(edict_t *e, const float *viewangles, float forwardmove, float sidemove, float upmove,
                                unsigned short buttons, byte impulse, byte msec)
{
   (void)upmove;
   (void)impulse;
   sim_player_t &player = sim_player(e);
   const float dt = msec * 0.001f;

   e->v.button = buttons;

   if (e->v.deadflag != DEAD_NO)
   {
      if ((buttons & IN_ATTACK) && player.die_time + SIM_RESPAWN_TIME < gpGlobals->time)
         sim_spawn(e);
      player.old_buttons = buttons;
      return;
   }

   if (e == bots[0].pEdict)
      sim_update_ammo(bots[0]);

   sim_unstick(e);
   sim_check_ground(e);
   sim_duck(e, buttons);

   edict_t *pLadder = sim_find_ladder(e);
   if (pLadder != NULL)
      sim_ladder_move(e, pLadder, Vector(viewangles), buttons, dt);
   else
   {
      e->v.movetype = MOVETYPE_WALK;
      sim_ground_and_air_move(e, Vector(viewangles), forwardmove, sidemove, buttons, dt);
   }

   sim_link(e);
   if (e->v.deadflag != DEAD_NO)
      return;

   if ((buttons & IN_USE) && !(player.old_buttons & IN_USE))
      sim_use(e);
   if (e == &mock_edicts[SIM_BOT])
      sim_weapon(bots[0], buttons);
   sim_touch(e);

   player.old_buttons = buttons;
}

static float sim_cvar_get_float(const char *name)
{
   return strcmp(name, "sv_gravity") == 0 ? SIM_GRAVITY : strcmp(name, "sv_maxspeed") == 0 ? 300.0f : 0.0f;
}

static const char *sim_cvar_get_string(const char *name) { (void)name; return ""; }

static void sim_frame(void)
{
   gpGlobals->time += sim_frame_time;
   gpGlobals->frametime = sim_frame_time;

   sim_lift_think();
   if (pSoundEnt->m_nextthink <= gpGlobals->time)
      pSoundEnt->Think();
   for (int i = 0; i < SIM_MAX_PLAYERS; i++)
      if (bots[i].is_used)
         BotThink(bots[i]);

   // hooks of dll.cpp
   for (int i = 1; i <= SIM_MAX_PLAYERS; i++)
      if (!mock_edicts[i].free)
      {
         CheckPlayerChatProtection(&mock_edicts[i]);
         GatherPlayerData(&mock_edicts[i]);
         SaveAliveStatus(&mock_edicts[i]);
      }
}

static void sim_reset(void)
{
   mock_reset();
   box_world_reset();
   mock_trace_hull_fn = mock_trace_line_fn = sim_trace;

   g_engfuncs.pfnRunPlayerMove = sim_run_player_move;
   g_engfuncs.pfnCVarGetFloat = sim_cvar_get_float;
   g_engfuncs.pfnCVarGetString = sim_cvar_get_string;

   mock_set_classname(&mock_edicts[0], "worldspawn");

   gpGlobals->time = 100;
   gpGlobals->deathmatch = 1;
   gpGlobals->maxClients = SIM_MAX_PLAYERS;

   memset(sim_players, 0, sizeof(sim_players));
   memset(&sim_lift, 0, sizeof(sim_lift));
   sim_weapons = (1u << VALVE_WEAPON_CROWBAR) | (1u << VALVE_WEAPON_MP5);
   sim_longjump = FALSE;
   sim_frame_time = 1.0f / 30.0f;

   for (int i = 1; i <= SIM_MAX_PLAYERS; i++)
   {
      edict_t *e = mock_alloc_edict();
      mock_set_classname(e, "player");
      e->v.netname = sim_string(i == SIM_BOT ? "bot" : "enemy");
      e->v.flags = FL_CLIENT;
      e->v.yaw_speed = e->v.pitch_speed = 20;
      e->free = (i != SIM_BOT);
   }
}

// Enemy is somewhere else until it is moved, bots do not attack right after spawn.
static void sim_add_enemy(void)
{
   edict_t *e = &mock_edicts[SIM_ENEMY];

   e->free = 0;
   sim_player(e).v_spawn = Vector(0, 0, -3000);
   sim_spawn(e);
}

static void sim_move_enemy(const Vector &v_origin)
{
   mock_edicts[SIM_ENEMY].v.origin = v_origin;
   mock_edicts[SIM_ENEMY].v.v_angle = Vector(0, 180, 0);
   sim_link(&mock_edicts[SIM_ENEMY]);
}

#endif // PLAYER_SIM_H
