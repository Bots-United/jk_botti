//
// JK_Botti - simple player physics and game rules for scenario tests
//
// Moves players in box_world.h with speeds and buttons that bots give to pfnRunPlayerMove. Follows
// pm_shared.c of the game and order of things in the engine. No water, pushing or conveyors.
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
#define SIM_SATCHELS       2
#define SIM_DEPLOY_TIME    0.5f    // weapon is not ready before that
#define SIM_LIFT_SPEED     200.0f
#define SIM_MAX_SPEED      320.0f
#define SIM_FRICTION       4.0f
#define SIM_EDGE_FRICTION  2.0f
#define SIM_STOP_SPEED     100.0f
#define SIM_ACCELERATE     10.0f
#define SIM_STEP_SIZE      18.0f
#define SIM_CLIMB_SPEED    200.0f
#define SIM_DUCK_SPEED     0.333f  // compared to standing
#define SIM_DUCK_TIME      400     // ms, for getting down
#define SIM_GRENADE_FUSE   3.0f
#define SIM_GRENADE_DAMAGE 100.0f
#define SIM_GRENADE_RADIUS 250.0f

typedef struct
{
   float die_time;
   float next_shot;
   float deploy_end;
   float gauss_start;      // >0 when charging
   float gauss_burn;       // last time charging took ammo
   int gauss_ammo_used;    // not told to player yet
   Vector v_spawn;
   int spawns;
   int shots;
   int hits;
   int mines;              // placed tripmines
   int satchel_state;      // attack 0 = throws, 1 = detonates, 2 = does nothing until weapon has been idle
   float satchel_idle;
   float next_satchel;
   int satchels_thrown;
   int detonations;
   float pin_pulled;       // >0 when holding a hand grenade that is about to explode
   int handgrenades;       // thrown ones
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
static qboolean sim_broken_satchels;   // cannot be detonated
static qboolean sim_fast_duck_climb;   // some game dlls do not slow down ducked player on ladder
static float sim_frame_time = 1.0f / 30.0f;   // default of botthinkfps

static string_t sim_string(const char *text) { return (string_t)(long)text; }
static sim_player_t &sim_player(const edict_t *e) { return sim_players[e - &mock_edicts[0]]; }
static qboolean sim_is_player(const edict_t *e) { return e != NULL && e >= &mock_edicts[1] && e <= &mock_edicts[SIM_MAX_PLAYERS]; }

// ============================================================
// Traces
// ============================================================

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

   if ((fNoMonsters & 0xff) || ptr->fAllSolid)
      return;

   for (int i = 1; i <= SIM_MAX_PLAYERS; i++)
   {
      edict_t *e = &mock_edicts[i];

      if (e != pentToSkip && e->v.solid == SOLID_SLIDEBOX &&
          !box_clip_trace(e->v.origin + e->v.mins, e->v.origin + e->v.maxs, e, v1, v2, hullNumber, ptr))
         break;
   }

   for (int i = 0; i < 3; i++)
      ptr->vecEndPos[i] = v1[i] + (v2[i] - v1[i]) * ptr->flFraction;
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

   if (sim_player(bot.pEdict).pin_pulled > 0)
      return;

   // released without shooting
   if (bot.current_weapon.iId != weapon)
   {
      sim_player(bot.pEdict).gauss_start = 0;
      sim_player(bot.pEdict).deploy_end = gpGlobals->time + SIM_DEPLOY_TIME;
      sim_player(bot.pEdict).satchel_idle = gpGlobals->time + 2.0f;
   }

   bot.current_weapon.iId = weapon;
   bot.current_weapon.iClip = (weapon == VALVE_WEAPON_GAUSS || weapon == VALVE_WEAPON_TRIPMINE || weapon == VALVE_WEAPON_SATCHEL || weapon == 0) ? -1 : 10;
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
   player.next_shot = player.gauss_start = player.pin_pulled = 0;
   player.satchel_state = 0;
   e->v.oldbuttons = 0;
   e->v.bInDuck = e->v.flDuckTime = 0;
   player.gauss_ammo_used = 0;

   if (e != &mock_edicts[SIM_BOT])
      return;

   bot_t &bot = bots[0];
   bot.b_longjump = sim_longjump;
   for (int i = 1; i < 32; i++)
      if ((sim_weapons & (1u << i)) && sim_ammo_index(i) >= 0)
         bot.m_rgAmmo[sim_ammo_index(i)] = (i == VALVE_WEAPON_SATCHEL) ? SIM_SATCHELS : SIM_AMMO;
   sim_select_weapon(bot, VALVE_WEAPON_MP5);
}

static void sim_remove_satchels(const edict_t *pOwner)
{
   edict_t *pSatchel = NULL;

   while (!FNullEnt(pSatchel = UTIL_FindEntityByClassname(pSatchel, "monster_satchel")))
      if (pSatchel->v.owner == pOwner)
         pSatchel->v.classname = 0;
}

static void sim_kill(edict_t *e)
{
   sim_remove_satchels(e);
   e->v.health = 0;
   e->v.deadflag = DEAD_DEAD;
   e->v.solid = SOLID_NOT;
   e->v.weapons = 0;
   e->v.movetype = MOVETYPE_TOSS;
   sim_player(e).die_time = gpGlobals->time;
   sim_player(e).gauss_start = sim_player(e).pin_pulled = 0;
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

   // unlike other traces, PM_PlayerTrace does not get out of solid
   if (tr.fStartSolid)
   {
      tr.flFraction = 0.0f;
      tr.vecEndPos = v_from;
   }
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

static void sim_unduck(edict_t *e)
{
   Vector v_origin = e->v.origin + Vector(0, 0, (e->v.flags & FL_ONGROUND) ? 18 : 0);

   if (!sim_has_room(e, v_origin, human_hull, dont_ignore_monsters))
      return;

   sim_set_hull(e, FALSE);
   e->v.bInDuck = e->v.flDuckTime = 0;
   e->v.origin = v_origin;
   sim_check_ground(e);
}

static void sim_duck(edict_t *e, int buttons)
{
   if (!(buttons & IN_DUCK))
   {
      if (e->v.bInDuck || (e->v.flags & FL_DUCKING))
         sim_unduck(e);
      return;
   }

   if (!(e->v.oldbuttons & IN_DUCK) && !(e->v.flags & FL_DUCKING))
   {
      e->v.flDuckTime = 1000;
      e->v.bInDuck = TRUE;
   }

   const qboolean on_ground = (e->v.flags & FL_ONGROUND) != 0;
   if (!e->v.bInDuck || (on_ground && e->v.flDuckTime > 1000 - SIM_DUCK_TIME))
      return;

   sim_set_hull(e, TRUE);
   e->v.bInDuck = FALSE;
   if (on_ground)
   {
      e->v.origin.z -= 18;
      sim_check_ground(e);
   }
}

static void sim_accelerate(edict_t *e, const Vector &v_dir, float speed, float limit, float dt)
{
   float add = fminf(speed, limit) - DotProduct(e->v.velocity, v_dir);
   if (add > 0)
      e->v.velocity = e->v.velocity + v_dir * fminf(add, SIM_ACCELERATE * speed * dt);
}

static Vector sim_clip_velocity(const Vector &v_velocity, const Vector &v_normal)
{
   Vector v_out = v_velocity - v_normal * DotProduct(v_velocity, v_normal);

   for (int i = 0; i < 3; i++)
      if (v_out[i] > -0.1f && v_out[i] < 0.1f)
         v_out[i] = 0;
   return v_out;
}

// Slides along all the surfaces that are in the way
static void sim_fly_move(edict_t *e, float dt)
{
   const Vector v_primal = e->v.velocity;
   Vector v_original = e->v.velocity, planes[5];
   int num_planes = 0;
   float moved = 0;

   for (int bump = 0; bump < 4 && !e->v.velocity.is_zero_vector(); bump++)
   {
      TraceResult tr;

      sim_trace_player(e, e->v.origin, e->v.origin + e->v.velocity * dt, tr);
      if (tr.fAllSolid || tr.fStartSolid)
         break;

      moved += tr.flFraction;
      if (tr.flFraction > 0)
      {
         e->v.origin = tr.vecEndPos;
         v_original = e->v.velocity;
         num_planes = 0;
      }
      if (tr.flFraction >= 1.0f)
         return;

      dt -= dt * tr.flFraction;
      planes[num_planes++] = tr.vecPlaneNormal;

      if (e->v.movetype == MOVETYPE_WALK && !(e->v.flags & FL_ONGROUND))
      {
         Vector v_new = v_original;

         for (int i = 0; i < num_planes; i++)
         {
            v_new = sim_clip_velocity(v_original, planes[i]);
            if (planes[i].z > 0.7f)
               v_original = v_new;
         }
         e->v.velocity = v_original = v_new;
         continue;
      }

      int i, j;
      for (i = 0; i < num_planes; i++)
      {
         e->v.velocity = sim_clip_velocity(v_original, planes[i]);
         for (j = 0; j < num_planes; j++)
            if (j != i && DotProduct(e->v.velocity, planes[j]) < 0)
               break;
         if (j == num_planes)
            break;
      }

      if (i == num_planes)
      {
         if (num_planes != 2)
         {
            e->v.velocity = Vector(0, 0, 0);
            break;
         }
         const Vector v_crease = CrossProduct(planes[0], planes[1]);
         e->v.velocity = v_crease * DotProduct(v_crease, e->v.velocity);
      }

      if (DotProduct(e->v.velocity, v_primal) <= 0)
      {
         e->v.velocity = Vector(0, 0, 0);
         break;
      }
   }

   if (moved <= 0)
      e->v.velocity = Vector(0, 0, 0);
}

static void sim_walk_move(edict_t *e, const Vector &v_dir, float speed, float dt)
{
   TraceResult tr;

   e->v.velocity.z = 0;
   sim_accelerate(e, v_dir, speed, speed, dt);
   if (e->v.velocity.Length() < 1.0f)
   {
      e->v.velocity = Vector(0, 0, 0);
      return;
   }

   const Vector v_start = e->v.origin, v_velocity = e->v.velocity;

   sim_trace_player(e, v_start, v_start + v_velocity * dt, tr);
   if (tr.flFraction >= 1.0f)
   {
      e->v.origin = tr.vecEndPos;
      return;
   }

   sim_fly_move(e, dt);
   const Vector v_low = e->v.origin, v_low_velocity = e->v.velocity;

   // over a step when that gets at least as far
   e->v.origin = v_start;
   e->v.velocity = v_velocity;
   sim_trace_player(e, v_start, v_start + Vector(0, 0, SIM_STEP_SIZE), tr);
   if (!tr.fStartSolid)
      e->v.origin = tr.vecEndPos;
   sim_fly_move(e, dt);
   sim_trace_player(e, e->v.origin, e->v.origin - Vector(0, 0, SIM_STEP_SIZE), tr);
   if (!tr.fStartSolid)
      e->v.origin = tr.vecEndPos;

   if (tr.vecPlaneNormal.z < 0.7f || (v_low - v_start).Make2D().Length() > (e->v.origin - v_start).Make2D().Length())
   {
      e->v.origin = v_low;
      e->v.velocity = v_low_velocity;
   }
   else
      e->v.velocity.z = v_low_velocity.z;
}

static void sim_friction(edict_t *e, float dt)
{
   const float speed = e->v.velocity.Length();
   if (speed < 0.1f)
      return;

   // PM_Friction traces with the hull of player and not a point: hull starts inside of the floor until
   // center of player is past the edge, so only then stops faster
   Vector v_ahead = e->v.origin + e->v.velocity * (16.0f / speed);
   v_ahead.z = e->v.origin.z + e->v.mins.z;
   TraceResult tr;
   sim_trace_player(e, v_ahead, v_ahead - Vector(0, 0, 34), tr);

   const float friction = SIM_FRICTION * ((tr.flFraction >= 1.0f) ? SIM_EDGE_FRICTION : 1.0f);
   e->v.velocity = e->v.velocity * (fmaxf(0, speed - fmaxf(speed, SIM_STOP_SPEED) * friction * dt) / speed);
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

static void sim_ladder_velocity(edict_t *e, edict_t *pLadder, const Vector &v_angles, int buttons)
{
   TraceResult tr;

   e->v.movetype = MOVETYPE_FLY;

   g_engfuncs.pfnTraceModel(e->v.origin, (pLadder->v.absmin + pLadder->v.absmax) * 0.5f, point_hull, pLadder, &tr);
   if (tr.flFraction >= 1.0f)
      return;

   const Vector v_normal = tr.vecPlaneNormal;

   if (buttons & IN_JUMP)
   {
      e->v.movetype = MOVETYPE_WALK;
      e->v.velocity = v_normal * 270.0f;
      return;
   }

   const float speed = SIM_CLIMB_SPEED * (((e->v.flags & FL_DUCKING) && !sim_fast_duck_climb) ? SIM_DUCK_SPEED : 1.0f);
   const float forward = ((buttons & IN_FORWARD) ? speed : 0.0f) - ((buttons & IN_BACK) ? speed : 0.0f);
   const float side = ((buttons & IN_MOVERIGHT) ? speed : 0.0f) - ((buttons & IN_MOVELEFT) ? speed : 0.0f);
   const Vector v_move = UTIL_AnglesToForward(v_angles) * forward + UTIL_AnglesToRight(v_angles) * side;
   const float away = DotProduct(v_move, v_normal);

   // moving towards the ladder goes up, but not when right above it
   const Vector v_up = CrossProduct(v_normal, CrossProduct(Vector(0, 0, 1), v_normal).Normalize());
   e->v.velocity = v_move - v_normal * away - v_up * away;

   // only what is right below the center of player counts as floor
   if (away > 0 && POINT_CONTENTS(e->v.origin + Vector(0, 0, e->v.mins.z - 1)) == CONTENTS_SOLID)
      e->v.velocity = e->v.velocity + v_normal * SIM_CLIMB_SPEED;
}

static void sim_jump(edict_t *e, const Vector &v_angles, float half_gravity)
{
   if (!(e->v.flags & FL_ONGROUND) || (e->v.oldbuttons & IN_JUMP))
      return;

   const float speed = e->v.velocity.Length();

   e->v.flags &= ~FL_ONGROUND;
   if (speed > 1.7f * SIM_MAX_SPEED)
      e->v.velocity = e->v.velocity * (1.7f * SIM_MAX_SPEED / speed * 0.65f);

   if (sim_longjump && e == &mock_edicts[SIM_BOT] && (e->v.button & IN_DUCK) && e->v.flDuckTime > 0 && e->v.velocity.Length() > 50)
   {
      // shorter when looking up or down
      e->v.velocity = UTIL_AnglesToForward(v_angles) * LONGJUMP_SPEED;
      e->v.velocity.z = LONGJUMP_UP_SPEED;
   }
   else
      e->v.velocity.z = JUMP_UP_SPEED;

   e->v.velocity.z -= half_gravity;
}

static void sim_ground_and_air_move(edict_t *e, const Vector &v_angles, float forwardmove, float sidemove, int buttons, qboolean on_ladder, float dt)
{
   const float half_gravity = SIM_GRAVITY * dt * 0.5f;
   const Vector v_yaw(0, v_angles.y, 0);
   const Vector v_wish = UTIL_AnglesToForward(v_yaw) * forwardmove + UTIL_AnglesToRight(v_yaw) * sidemove;
   const float speed = v_wish.Length();
   const Vector v_dir = (speed > 0) ? v_wish.Normalize() : Vector(0, 0, 0);

   e->v.velocity.z -= half_gravity;

   if ((buttons & IN_JUMP) && !on_ladder)
      sim_jump(e, v_angles, half_gravity);

   if (e->v.flags & FL_ONGROUND)
   {
      e->v.velocity.z = 0;
      sim_friction(e, dt);
      sim_walk_move(e, v_dir, speed, dt);
   }
   else
   {
      sim_accelerate(e, v_dir, speed, 30.0f, dt);
      sim_fly_move(e, dt);
   }

   sim_check_ground(e);

   if (e->v.flags & FL_ONGROUND)
      e->v.velocity.z = 0;
   else
      e->v.velocity.z -= half_gravity;
}

static void sim_move(edict_t *e, const Vector &v_angles, float forwardmove, float sidemove, int buttons, int msec)
{
   const float dt = msec * 0.001f;
   const float speed = sqrtf(forwardmove * forwardmove + sidemove * sidemove);
   float scale = (speed > SIM_MAX_SPEED) ? SIM_MAX_SPEED / speed : 1.0f;

   e->v.flDuckTime = MAX(0, e->v.flDuckTime - msec);
   sim_unstick(e);
   sim_check_ground(e);

   const float fall_speed = (e->v.flags & FL_ONGROUND) ? 0.0f : -e->v.velocity.z;
   edict_t *pLadder = sim_find_ladder(e);

   if (e->v.flags & FL_DUCKING)
      scale *= SIM_DUCK_SPEED;
   sim_duck(e, buttons);

   if (pLadder != NULL)
      sim_ladder_velocity(e, pLadder, v_angles, buttons);
   else
      e->v.movetype = MOVETYPE_WALK;

   if ((e->v.flags & FL_ONGROUND) && (buttons & IN_USE))
      e->v.velocity = e->v.velocity * 0.3f;

   if (e->v.movetype == MOVETYPE_FLY)
      sim_fly_move(e, dt);
   else
      sim_ground_and_air_move(e, v_angles, forwardmove * scale, sidemove * scale, buttons, pLadder != NULL, dt);

   if ((e->v.flags & FL_ONGROUND) && fall_speed > 580.0f)
      sim_damage(e, (fall_speed - 580.0f) * 100.0f / (1024.0f - 580.0f));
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

// Stays where it was thrown
static void sim_throw_satchel(bot_t &bot)
{
   sim_player_t &player = sim_player(bot.pEdict);
   int &ammo = bot.m_rgAmmo[sim_ammo_index(VALVE_WEAPON_SATCHEL)];

   if (ammo <= 0)
      return;

   edict_t *pSatchel = mock_alloc_edict();
   mock_set_classname(pSatchel, "monster_satchel");
   pSatchel->v.owner = bot.pEdict;
   pSatchel->v.origin = bot.pEdict->v.origin;

   ammo--;
   player.satchels_thrown++;
   player.satchel_state = 1;
   player.next_satchel = gpGlobals->time + 1.0f;
}

static void sim_detonate_satchels(bot_t &bot)
{
   sim_player_t &player = sim_player(bot.pEdict);
   edict_t *pSatchel = NULL;

   player.satchel_state = 2;
   player.satchel_idle = gpGlobals->time + 0.5f;
   if (sim_broken_satchels)
      return;

   player.detonations++;
   while (!FNullEnt(pSatchel = UTIL_FindEntityByClassname(pSatchel, "monster_satchel")))
      for (int i = 1; i <= SIM_MAX_PLAYERS; i++)
      {
         const float distance = (mock_edicts[i].v.origin - pSatchel->v.origin).Length();
         if (pSatchel->v.owner == bot.pEdict && distance < 375.0f)
            sim_damage(&mock_edicts[i], 150.0f - 0.4f * distance);
      }
   sim_remove_satchels(bot.pEdict);
}

// Secondary attack throws always, and is checked before primary
static void sim_satchel(bot_t &bot, int buttons)
{
   sim_player_t &player = sim_player(bot.pEdict);

   if (!(buttons & (IN_ATTACK | IN_ATTACK2)))
   {
      if (player.satchel_state == 2 && player.satchel_idle <= gpGlobals->time)
         player.satchel_state = 0;
      return;
   }

   if (player.satchel_state == 2 || player.next_satchel > gpGlobals->time)
      return;

   if ((buttons & IN_ATTACK2) || player.satchel_state == 0)
      sim_throw_satchel(bot);
   else
      sim_detonate_satchels(bot);
}

static void sim_throw_handgrenade(bot_t &bot)
{
   edict_t *e = bot.pEdict;
   sim_player_t &player = sim_player(e);
   Vector v_angle = e->v.v_angle;

   v_angle.x = -10.0f + v_angle.x * ((v_angle.x < 0) ? 80.0f / 90.0f : 100.0f / 90.0f);

   edict_t *pGrenade = mock_alloc_edict();
   mock_set_classname(pGrenade, "grenade");
   pGrenade->v.owner = e;
   pGrenade->v.dmgtime = player.pin_pulled + SIM_GRENADE_FUSE;
   pGrenade->v.origin = GetGunPosition(e) + UTIL_AnglesToForward(v_angle) * 16.0f;
   pGrenade->v.velocity = UTIL_AnglesToForward(v_angle) * fminf((90.0f - v_angle.x) * 6.5f, 1000.0f) + e->v.velocity;

   player.pin_pulled = 0;
   player.next_shot = gpGlobals->time + 0.5f;
   player.handgrenades++;
   bot.current_weapon.iAmmo1 = --bot.m_rgAmmo[sim_ammo_index(VALVE_WEAPON_HANDGRENADE)];
}

// Pin is pulled by pressing fire, and grenade thrown after releasing it but not before 0.5 seconds
static void sim_hold_handgrenade(bot_t &bot, int buttons)
{
   sim_player_t &player = sim_player(bot.pEdict);

   if (player.next_shot > gpGlobals->time)
      return;

   if (!(buttons & IN_ATTACK) && player.pin_pulled > 0)
      sim_throw_handgrenade(bot);
   else if ((buttons & IN_ATTACK) && player.pin_pulled <= 0 && bot.m_rgAmmo[sim_ammo_index(VALVE_WEAPON_HANDGRENADE)] > 0)
   {
      player.pin_pulled = gpGlobals->time;
      player.next_shot = gpGlobals->time + 0.5f;
   }
}

static void sim_explode(edict_t *pGrenade)
{
   for (int i = 1; i <= SIM_MAX_PLAYERS; i++)
   {
      edict_t *e = &mock_edicts[i];
      TraceResult tr;

      UTIL_TraceLine(pGrenade->v.origin + Vector(0, 0, 1), e->v.origin, ignore_monsters, NULL, &tr);
      const float damage = SIM_GRENADE_DAMAGE * (1.0f - (e->v.origin - pGrenade->v.origin).Length() / SIM_GRENADE_RADIUS);
      if (!e->free && tr.flFraction >= 1.0f && damage > 0)
         sim_damage(e, damage);
   }
   pGrenade->v.classname = 0;
}

static void sim_handgrenade_think(void)
{
   edict_t *e = NULL;

   while (!FNullEnt(e = UTIL_FindEntityByClassname(e, "grenade")))
   {
      TraceResult tr;

      // placed by the test
      if (e->v.dmgtime <= 0)
         continue;

      e->v.velocity.z -= SIM_GRAVITY * 0.5f * sim_frame_time;
      UTIL_TraceLine(e->v.origin, e->v.origin + e->v.velocity * sim_frame_time, ignore_monsters, NULL, &tr);
      e->v.origin = tr.vecEndPos;
      if (tr.flFraction < 1.0f)
      {
         e->v.velocity = e->v.velocity - tr.vecPlaneNormal * (DotProduct(e->v.velocity, tr.vecPlaneNormal) * 1.2f);
         if (tr.vecPlaneNormal.z > 0.7f && e->v.velocity.z < SIM_GRAVITY * sim_frame_time)
            e->v.velocity = Vector(e->v.velocity.x * 0.64f, e->v.velocity.y * 0.64f, 0);
      }

      if (e->v.dmgtime <= gpGlobals->time)
         sim_explode(e);
   }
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

// Crowbar that does not reach anything straight ahead hits what is nearest around there.
static void sim_swing_beside(edict_t *e, const Vector &v_start, const Vector &v_end, TraceResult &tr)
{
   UTIL_TraceHull(v_start, v_end, dont_ignore_monsters, head_hull, e, &tr);
   if (tr.flFraction >= 1.0f || sim_is_player(tr.pHit))
      return;

   const Vector v_far = v_start + (tr.vecEndPos - v_start) * 2.0f;
   float nearest = 9999.0f;

   UTIL_TraceLine(v_start, v_far, dont_ignore_monsters, e, &tr);
   for (int i = 0; i < 8 && (i > 0 || tr.flFraction >= 1.0f); i++)
   {
      TraceResult corner;
      UTIL_TraceLine(v_start, v_far + Vector((i & 1) ? 16 : -16, (i & 2) ? 16 : -16, (i & 4) ? 18 : -18), dont_ignore_monsters, e, &corner);

      const float distance = (corner.vecEndPos - v_start).Length();
      if (corner.flFraction < 1.0f && distance < nearest)
      {
         nearest = distance;
         tr = corner;
      }
   }
}

static void sim_weapon(bot_t &bot, int buttons)
{
   edict_t *e = bot.pEdict;
   sim_player_t &player = sim_player(e);
   int weapon = bot.current_weapon.iId;

   if (player.deploy_end > gpGlobals->time)
      return;

   if (weapon == VALVE_WEAPON_SATCHEL)
   {
      sim_satchel(bot, buttons);
      return;
   }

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

   if (weapon == VALVE_WEAPON_HANDGRENADE)
   {
      sim_hold_handgrenade(bot, buttons);
      return;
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
      sim_swing_beside(e, v_start, v_end, tr);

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

static void sim_run_player_move(edict_t *e, const float *viewangles, float forwardmove, float sidemove, float upmove,
                                unsigned short buttons, byte impulse, byte msec)
{
   (void)upmove;
   (void)impulse;
   sim_player_t &player = sim_player(e);

   e->v.button = buttons;

   if (e->v.deadflag != DEAD_NO)
   {
      if ((buttons & IN_ATTACK) && player.die_time + SIM_RESPAWN_TIME < gpGlobals->time)
         sim_spawn(e);
      e->v.oldbuttons = buttons;
      return;
   }

   if (e == bots[0].pEdict)
      sim_update_ammo(bots[0]);

   sim_move(e, Vector(viewangles), forwardmove, sidemove, buttons, msec);

   sim_link(e);
   if (e->v.deadflag != DEAD_NO)
      return;

   if ((buttons & IN_USE) && !(e->v.oldbuttons & IN_USE))
      sim_use(e);
   if (e == &mock_edicts[SIM_BOT])
      sim_weapon(bots[0], buttons);
   sim_touch(e);

   e->v.oldbuttons = buttons;
}

static float sim_cvar_get_float(const char *name)
{
   return strcmp(name, "sv_gravity") == 0 ? SIM_GRAVITY : strcmp(name, "sv_maxspeed") == 0 ? SIM_MAX_SPEED : 0.0f;
}

static int sim_point_contents(const float *point)
{
   for (int i = 0; i < num_boxes; i++)
      if (box_edicts[i] == NULL && point[0] > boxes[i].mins[0] && point[0] < boxes[i].maxs[0] && point[1] > boxes[i].mins[1] &&
          point[1] < boxes[i].maxs[1] && point[2] > boxes[i].mins[2] && point[2] < boxes[i].maxs[2])
         return CONTENTS_SOLID;

   return CONTENTS_EMPTY;
}

static const char *sim_cvar_get_string(const char *name) { (void)name; return ""; }

static void sim_frame(void)
{
   gpGlobals->time += sim_frame_time;
   gpGlobals->frametime = sim_frame_time;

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

   // entities move after StartFrame of dll
   sim_lift_think();
   sim_handgrenade_think();
}

static void sim_reset(void)
{
   mock_reset();
   box_world_reset();
   mock_trace_hull_fn = mock_trace_line_fn = sim_trace;

   g_engfuncs.pfnRunPlayerMove = sim_run_player_move;
   g_engfuncs.pfnCVarGetFloat = sim_cvar_get_float;
   g_engfuncs.pfnPointContents = sim_point_contents;
   g_engfuncs.pfnCVarGetString = sim_cvar_get_string;

   mock_set_classname(&mock_edicts[0], "worldspawn");

   gpGlobals->time = 100;
   gpGlobals->deathmatch = 1;
   gpGlobals->maxClients = SIM_MAX_PLAYERS;

   memset(sim_players, 0, sizeof(sim_players));
   memset(&sim_lift, 0, sizeof(sim_lift));
   sim_weapons = (1u << VALVE_WEAPON_CROWBAR) | (1u << VALVE_WEAPON_MP5);
   sim_longjump = sim_fast_duck_climb = sim_broken_satchels = FALSE;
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
