//
// JK_Botti - be more human!
//
// jump_links.cpp
//
// Lists places where bots can jump on a map, without HLDS. Search and waypoint code are the real ones of the plugin,
// traces are done against the hulls of the map file. Build with "make jump_links".
//
// Waypoints that plugin adds for lifts and items are missing, and brush entities that rotate are not turned, so
// some maps have a few places more or less than on the server.
//

#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

// waypoint file is given by its path
#define UTIL_BuildFileName_N JumpLinksFileName
#include "../waypoint.cpp"
#undef UTIL_BuildFileName_N

#include "../bot_jump.cpp"
#include "../tests/engine_mock.h"

#define BSP_VERSION       30
#define BSP_ENTITIES      0
#define BSP_PLANES        1
#define BSP_NODES         5
#define BSP_CLIPNODES     9
#define BSP_LEAFS         10
#define BSP_MODELS        14
#define BSP_NUM_LUMPS     15
#define BSP_DIST_EPSILON  0.03125f
#define BSP_MAX_DEPTH     1000 // of tree, real maps are far below
#define BSP_CURRENT_FIRST -9   // contents of moving water
#define BSP_CURRENT_LAST  -14

typedef struct { int version; struct { int offset, length; } lumps[BSP_NUM_LUMPS]; } bsp_header_t;
typedef struct { float normal[3]; float dist; int type; } bsp_plane_t;
typedef struct { int plane; short children[2]; short mins[3], maxs[3]; unsigned short first_face, num_faces; } bsp_node_t;
typedef struct { int plane; short children[2]; } bsp_clipnode_t;
typedef struct { int contents; char unused[24]; } bsp_leaf_t;
typedef struct { float mins[3], maxs[3], origin[3]; int headnode[4]; int visleafs, first_face, num_faces; } bsp_model_t;

typedef std::map<std::string, std::string> keyvalues_t;

// children: node, or contents when negative
typedef struct { int plane; int children[2]; } hull_node_t;

static std::vector<bsp_plane_t> bsp_planes;
static std::vector<hull_node_t> bsp_hulls[2];  // points, players
static std::vector<bsp_model_t> bsp_models;
static std::vector<keyvalues_t> map_keyvalues;
static std::vector<edict_t> map_edicts;
static std::vector<int> map_model_of;          // brush model of entity, -1 = none
static std::string waypoint_path;
static long long num_traces;


void JumpLinksFileName(char *filename, int size, char *arg1, char *arg2)
{
   (void)arg1;
   // stored matrix is not used, links need only the waypoints
   const char *suffix = strstr(arg2, ".matrix") ? ".not-used" : "";

   safevoid_snprintf(filename, size, "%s%s", waypoint_path.c_str(), suffix);
}


static const char *MapKey(const keyvalues_t &keyvalues, const char *key)
{
   keyvalues_t::const_iterator it = keyvalues.find(key);

   return it == keyvalues.end() ? "" : it->second.c_str();
}


template <typename T> static bool BspReadLump(const std::string &data, int lump, std::vector<T> &items)
{
   const bsp_header_t *header = (const bsp_header_t *)data.data();
   int offset = header->lumps[lump].offset, length = header->lumps[lump].length;

   if (offset < 0 || length < 0 || (size_t)offset + length > data.size())
      return false;

   items.resize(length / sizeof(T));
   if (!items.empty())
      memcpy(&items[0], &data[offset], items.size() * sizeof(T));
   return true;
}


// Engine turns key "angle" to angles: -1 is up, other negative ones are down.
static void MapSetKey(keyvalues_t &keyvalues, const std::string &key, const std::string &value)
{
   if (key != "angle")
   {
      keyvalues[key] = value;
      return;
   }

   const float angle = atof(value.c_str());
   Vector v_angles(0, 0, 0);
   char angles[128];

   sscanf(MapKey(keyvalues, "angles"), "%f %f %f", &v_angles.x, &v_angles.y, &v_angles.z);
   v_angles = (angle >= 0.0f) ? Vector(v_angles.x, angle, v_angles.z) : Vector(((int)angle == -1) ? -90 : 90, 0, 0);
   safevoid_snprintf(angles, sizeof(angles), "%f %f %f", v_angles.x, v_angles.y, v_angles.z);
   keyvalues["angles"] = angles;
}


static void MapReadEntities(const std::vector<char> &text)
{
   std::vector<std::string> strings;

   for (size_t i = 0; i < text.size(); i++)
   {
      if (text[i] == '{')
         strings.clear();
      else if (text[i] == '"')
      {
         size_t end = std::find(text.begin() + i + 1, text.end(), '"') - text.begin();
         strings.push_back(std::string(text.begin() + i + 1, text.begin() + end));
         i = end;
      }
      else if (text[i] == '}')
      {
         keyvalues_t keyvalues;
         for (size_t k = 0; k + 1 < strings.size(); k += 2)
            MapSetKey(keyvalues, strings[k], strings[k + 1]);
         map_keyvalues.push_back(keyvalues);
      }
   }
}


static bool MapIsClass(const edict_t &e, const char *const names[])
{
   for (int i = 0; names[i] != NULL; i++)
      if (strcmp(STRING(e.v.classname), names[i]) == 0)
         return true;
   return false;
}


// Is entity solid when map starts, as set by game dll.
static int MapSolid(const edict_t &e)
{
   static const char *const liquids[] = { "func_water", "func_door", "func_door_rotating", "momentary_door", NULL };
   static const char *const triggers[] = { "trigger_hurt", "trigger_push", "trigger_teleport", NULL };
   static const char *const solids[] = {
      "worldspawn", "func_wall", "func_conveyor", "func_breakable", "func_pushable", "func_plat", "func_platrot",
      "func_train", "func_tracktrain", "func_trackchange", "func_trackautochange", "func_button", "func_rot_button",
      "momentary_rot_button", "func_healthcharger", "func_recharge", "func_tank", "func_tankmortar", "func_tanklaser",
      "func_tankrocket", "func_guntarget", "func_door", "func_door_rotating", "momentary_door", "func_water", NULL };
   static const struct { const char *name; int not_solid_flag; } switched[] = {
      { "func_wall_toggle", 1 }, { "func_rotating", 64 }, { "func_pendulum", 8 } };

   if (MapIsClass(e, liquids) && e.v.skin != 0)
      return SOLID_NOT;
   if (MapIsClass(e, triggers))
      return (e.v.spawnflags & 2) && strcmp(STRING(e.v.classname), "trigger_teleport") != 0 ? SOLID_NOT : SOLID_TRIGGER;
   if (MapIsClass(e, solids))
      return SOLID_BSP;
   for (unsigned int i = 0; i < ARRAYSIZE(switched); i++)
      if (strcmp(STRING(e.v.classname), switched[i].name) == 0 && !(e.v.spawnflags & switched[i].not_solid_flag))
         return SOLID_BSP;
   return SOLID_NOT;
}


// Game dll has own angles for up and down.
static Vector MapMoveDirection(const keyvalues_t &keyvalues)
{
   Vector v_angles(0, 0, 0);

   sscanf(MapKey(keyvalues, "angles"), "%f %f %f", &v_angles.x, &v_angles.y, &v_angles.z);
   if (v_angles == Vector(0, -1, 0))
      return Vector(0, 0, 1);
   if (v_angles == Vector(0, -2, 0))
      return Vector(0, 0, -1);

   return UTIL_AnglesToForward(v_angles);
}


static Vector MapStartOrigin(const keyvalues_t &keyvalues, const edict_t &e)
{
   const Vector size = e.v.maxs - e.v.mins;
   Vector origin(0, 0, 0);

   sscanf(MapKey(keyvalues, "origin"), "%f %f %f", &origin.x, &origin.y, &origin.z);

   // lift without name waits at the bottom
   if ((strcmp(STRING(e.v.classname), "func_plat") == 0 || strcmp(STRING(e.v.classname), "func_platrot") == 0) && !e.v.targetname)
   {
      float height = atof(MapKey(keyvalues, "height"));
      origin.z -= (height != 0.0f) ? height : size.z - 8.0f;
   }

   // door that starts open
   if (strcmp(STRING(e.v.classname), "func_door") == 0 && (e.v.spawnflags & 1))
   {
      const Vector v_dir = MapMoveDirection(keyvalues);
      float distance = fabsf(v_dir.x * (size.x - 2.0f)) + fabsf(v_dir.y * (size.y - 2.0f)) + fabsf(v_dir.z * (size.z - 2.0f));
      return origin + v_dir * (distance - atof(MapKey(keyvalues, "lip")));
   }

   // trains start from the first corner or track
   const bool is_track_train = strcmp(STRING(e.v.classname), "func_tracktrain") == 0;

   if ((is_track_train || strcmp(STRING(e.v.classname), "func_train") == 0) && e.v.target)
      for (size_t i = 0; i < map_keyvalues.size(); i++)
         if (strcmp(MapKey(map_keyvalues[i], "targetname"), STRING(e.v.target)) == 0)
         {
            sscanf(MapKey(map_keyvalues[i], "origin"), "%f %f %f", &origin.x, &origin.y, &origin.z);
            return is_track_train ? origin + Vector(0, 0, atof(MapKey(keyvalues, "height"))) : origin - (e.v.mins + e.v.maxs) * 0.5f;
         }

   return origin;
}


// Number of brush model, -1 when name is not one. World is not a model for other entities.
static int MapBrushModel(const char *model)
{
   const int index = (*model == '*') ? atoi(model + 1) : 0;
   char name[16];

   safevoid_snprintf(name, sizeof(name), "*%d", index);
   return (index > 0 && index < (int)bsp_models.size() && strcmp(model, name) == 0) ? index : -1;
}


// Strings are offsets to one buffer like in the engine, 0 is the empty string.
static string_t MapString(const std::string &value)
{
   static std::string buffer(1, '\0');
   const size_t offset = value.empty() ? 0 : buffer.size();

   if (offset > 0)
      buffer.append(value.c_str(), value.size() + 1);
   gpGlobals->pStringBase = buffer.data();

   return offset;
}


static void MapSpawnEntities(void)
{
   // two pointers to the edicts are compared as offsets, so they have to stay in place
   map_edicts.assign(map_keyvalues.size(), edict_t());
   map_model_of.assign(map_keyvalues.size(), -1);

   for (size_t i = 0; i < map_keyvalues.size(); i++)
   {
      const keyvalues_t &keyvalues = map_keyvalues[i];
      edict_t &e = map_edicts[i];
      const int index = (i == 0) ? 0 : MapBrushModel(MapKey(keyvalues, "model"));

      e.v.pContainingEntity = &e;
      e.v.classname = MapString(MapKey(keyvalues, "classname"));
      e.v.targetname = MapString(MapKey(keyvalues, "targetname"));
      e.v.target = MapString(MapKey(keyvalues, "target"));
      e.v.spawnflags = atoi(MapKey(keyvalues, "spawnflags"));
      e.v.skin = atoi(MapKey(keyvalues, "skin"));
      if (!e.v.classname)
         continue;

      if (index >= 0)
      {
         map_model_of[i] = index;
         e.v.mins = Vector(bsp_models[index].mins);
         e.v.maxs = Vector(bsp_models[index].maxs);
         e.v.size = e.v.maxs - e.v.mins;
         e.v.solid = MapSolid(e);
         if (strcmp(STRING(e.v.classname), "func_ladder") == 0)
            e.v.skin = CONTENTS_LADDER;
      }

      e.v.origin = MapStartOrigin(keyvalues, e);
      e.v.absmin = e.v.origin + e.v.mins - Vector(1, 1, 1);
      e.v.absmax = e.v.origin + e.v.maxs + Vector(1, 1, 1);
   }
}


// Traces do not check the indexes, and are recursive. heights: 0 = not checked, -1 = parent of this node
static bool HullIsValid(const std::vector<hull_node_t> &hull, int num, std::vector<int> &heights, int depth = 0)
{
   if (num < 0)
      return true;
   if (num >= (int)hull.size() || heights[num] < 0 || hull[num].plane < 0 || hull[num].plane >= (int)bsp_planes.size())
      return false;
   if (depth + heights[num] >= BSP_MAX_DEPTH)
      return false;
   if (heights[num] > 0)
      return true;

   int height = 0;

   heights[num] = -1;
   for (int k = 0; k < 2; k++)
   {
      const int child = hull[num].children[k];

      if (!HullIsValid(hull, child, heights, depth + 1))
         return false;
      if (child >= 0)
         height = MAX(height, heights[child]);
   }
   heights[num] = height + 1;

   return true;
}


static bool MapCheckHulls(void)
{
   for (int k = 0; k < 4; k++)
   {
      const std::vector<hull_node_t> &hull = bsp_hulls[k != point_hull];
      std::vector<int> heights(hull.size(), 0);

      for (size_t i = 0; i < bsp_models.size(); i++)
      {
         int &first = bsp_models[i].headnode[k];

         // brush that players can go through has no hull
         if (first == (int)hull.size())
            first = CONTENTS_EMPTY;
         if (!HullIsValid(hull, first, heights))
            return false;
      }
   }
   return true;
}


static bool MapLoad(const char *path)
{
   std::vector<bsp_node_t> nodes;
   std::vector<bsp_clipnode_t> clipnodes;
   std::vector<bsp_leaf_t> leafs;
   std::vector<char> text;
   std::string data;
   char buffer[65536];
   size_t count;

   FILE *file = fopen(path, "rb");
   if (file == NULL)
      return false;
   while ((count = fread(buffer, 1, sizeof(buffer), file)) > 0)
      data.append(buffer, count);
   fclose(file);

   if (data.size() < sizeof(bsp_header_t) || ((const bsp_header_t *)data.data())->version != BSP_VERSION ||
       !BspReadLump(data, BSP_PLANES, bsp_planes) || !BspReadLump(data, BSP_NODES, nodes) ||
       !BspReadLump(data, BSP_CLIPNODES, clipnodes) || !BspReadLump(data, BSP_LEAFS, leafs) ||
       !BspReadLump(data, BSP_MODELS, bsp_models) || !BspReadLump(data, BSP_ENTITIES, text) || bsp_models.empty())
      return false;

   bsp_hulls[0].clear();
   bsp_hulls[1].clear();
   map_keyvalues.clear();

   for (size_t i = 0; i < nodes.size(); i++)
   {
      hull_node_t node = { nodes[i].plane, { nodes[i].children[0], nodes[i].children[1] } };
      for (int k = 0; k < 2; k++)
      {
         const size_t leaf = -1 - node.children[k];

         if (node.children[k] >= 0)
            continue;
         if (leaf >= leafs.size() || leafs[leaf].contents >= 0)
            return false;
         node.children[k] = leafs[leaf].contents;
      }
      bsp_hulls[0].push_back(node);
   }

   for (size_t i = 0; i < clipnodes.size(); i++)
   {
      hull_node_t node = { clipnodes[i].plane, { clipnodes[i].children[0], clipnodes[i].children[1] } };
      bsp_hulls[1].push_back(node);
   }

   MapReadEntities(text);
   if (map_keyvalues.empty() || !MapCheckHulls())
      return false;

   MapSpawnEntities();
   return true;
}


static float PlaneDistance(const bsp_plane_t &plane, const Vector &v)
{
   return DotProduct(Vector(plane.normal), v) - plane.dist;
}


static int HullContents(const std::vector<hull_node_t> &hull, int num, const Vector &v)
{
   while (num >= 0)
      num = hull[num].children[PlaneDistance(bsp_planes[hull[num].plane], v) < 0.0f];

   return num;
}


// Same steps as in the engine, so that traces stop at the same places. Returns FALSE when something was hit.
static bool HullTrace(const std::vector<hull_node_t> &hull, int first, int num, float start, float end, const Vector &v1, const Vector &v2, TraceResult &tr)
{
   if (num < 0)
   {
      if (num == CONTENTS_SOLID)
         tr.fStartSolid = TRUE;
      else
         tr.fAllSolid = FALSE;
      return true;
   }

   const bsp_plane_t &plane = bsp_planes[hull[num].plane];
   const float dist1 = PlaneDistance(plane, v1), dist2 = PlaneDistance(plane, v2);

   if (dist1 >= 0.0f && dist2 >= 0.0f)
      return HullTrace(hull, first, hull[num].children[0], start, end, v1, v2, tr);
   if (dist1 < 0.0f && dist2 < 0.0f)
      return HullTrace(hull, first, hull[num].children[1], start, end, v1, v2, tr);

   const int side = dist1 < 0.0f;
   float part = (dist1 + (side ? BSP_DIST_EPSILON : -BSP_DIST_EPSILON)) / (dist1 - dist2);
   part = MAX(0.0f, MIN(1.0f, part));

   float middle = start + (end - start) * part;
   Vector v_middle = v1 + (v2 - v1) * part;

   if (!HullTrace(hull, first, hull[num].children[side], start, middle, v1, v_middle, tr))
      return false;

   if (HullContents(hull, hull[num].children[!side], v_middle) != CONTENTS_SOLID)
      return HullTrace(hull, first, hull[num].children[!side], middle, end, v_middle, v2, tr);

   if (tr.fAllSolid)
      return false;

   tr.vecPlaneNormal = side ? -Vector(plane.normal) : Vector(plane.normal);

   while (HullContents(hull, first, v_middle) == CONTENTS_SOLID && part >= 0.1f)
   {
      part -= 0.1f;
      middle = start + (end - start) * part;
      v_middle = v1 + (v2 - v1) * part;
   }

   tr.flFraction = middle;
   tr.vecEndPos = v_middle;
   return false;
}


static void TraceEntity(int index, const Vector &v1, const Vector &v2, int hull, TraceResult &tr)
{
   const edict_t &e = map_edicts[index];
   const int model = map_model_of[index];
   const int first = (model < 0) ? CONTENTS_EMPTY : bsp_models[model].headnode[hull]; // ladders can be without model

   memset(&tr, 0, sizeof(tr));
   tr.fAllSolid = TRUE;
   tr.flFraction = 1.0f;
   tr.vecEndPos = v2 - e.v.origin;
   HullTrace(bsp_hulls[hull != point_hull], first, first, 0.0f, 1.0f, v1 - e.v.origin, v2 - e.v.origin, tr);

   if (tr.fAllSolid)
      tr.fStartSolid = TRUE;
   if (tr.fStartSolid)
   {
      tr.flFraction = 0.0f;
      tr.vecEndPos = v1 - e.v.origin;
   }
   tr.vecEndPos = tr.vecEndPos + e.v.origin;
   if (tr.flFraction < 1.0f)
      tr.pHit = &map_edicts[index];
}


static bool IsTouchingBox(const edict_t &e, const Vector &v1, const Vector &v2, const Vector &v_extent)
{
   for (int i = 0; i < 3; i++)
      if (MIN(v1[i], v2[i]) - v_extent[i] - 1.0f > e.v.absmax[i] || MAX(v1[i], v2[i]) + v_extent[i] + 1.0f < e.v.absmin[i])
         return false;
   return true;
}


static void MapTraceHull(const float *v1, const float *v2, int fNoMonsters, int hull, edict_t *pentToSkip, TraceResult *ptr)
{
   static const Vector v_extents[] = { Vector(0, 0, 0), Vector(16, 16, 36), Vector(32, 32, 32), Vector(16, 16, 18) };

   (void)fNoMonsters;
   num_traces++;
   TraceEntity(0, Vector(v1), Vector(v2), hull, *ptr);

   for (size_t i = 1; i < map_edicts.size() && !ptr->fAllSolid; i++)
   {
      TraceResult tr;

      if (map_model_of[i] < 0 || map_edicts[i].v.solid != SOLID_BSP || &map_edicts[i] == pentToSkip ||
          !IsTouchingBox(map_edicts[i], Vector(v1), Vector(v2), v_extents[hull]))
         continue;

      TraceEntity(i, Vector(v1), Vector(v2), hull, tr);

      if (tr.fStartSolid || tr.flFraction < ptr->flFraction)
      {
         tr.fStartSolid |= ptr->fStartSolid;
         *ptr = tr;
      }
   }
}


static void MapTraceLine(const float *v1, const float *v2, int fNoMonsters, edict_t *pentToSkip, TraceResult *ptr)
{
   MapTraceHull(v1, v2, fNoMonsters, point_hull, pentToSkip, ptr);
}


static void MapTraceModel(const float *v1, const float *v2, int hull, edict_t *pent, TraceResult *ptr)
{
   TraceEntity(pent - &map_edicts[0], Vector(v1), Vector(v2), hull, *ptr);
}


static int MapPointContents(const float *origin)
{
   const Vector v_origin(origin);
   int contents = HullContents(bsp_hulls[0], bsp_models[0].headnode[0], v_origin);

   if (contents <= BSP_CURRENT_FIRST && contents >= BSP_CURRENT_LAST)
      contents = CONTENTS_WATER;
   if (contents == CONTENTS_SOLID)
      return contents;

   for (size_t i = 1; i < map_edicts.size(); i++)
   {
      const edict_t &e = map_edicts[i];

      if (map_model_of[i] >= 0 && e.v.solid == SOLID_NOT && e.v.skin < CONTENTS_EMPTY && IsTouchingBox(e, v_origin, v_origin, Vector(-1, -1, -1)) &&
          HullContents(bsp_hulls[0], bsp_models[map_model_of[i]].headnode[0], v_origin - e.v.origin) != CONTENTS_EMPTY)
         return e.v.skin;
   }

   return contents;
}


static edict_t *MapFindEntityByString(edict_t *pentStart, const char *key, const char *value)
{
   for (size_t i = pentStart ? pentStart - &map_edicts[0] + 1 : 0; i < map_edicts.size(); i++)
      if (strcmp(MapKey(map_keyvalues[i], key), value) == 0)
         return &map_edicts[i];

   return NULL;
}


static int MapEntOffset(const edict_t *pEdict)
{
   return pEdict ? (const char *)pEdict - (const char *)&map_edicts[0] : 0;
}


static edict_t *MapEntOfOffset(int offset)
{
   return (edict_t *)((char *)&map_edicts[0] + offset);
}


static void MapPrint(const char *text)
{
   fputs(text, stdout);
}


static void MapInitEngine(const char *bsp_path)
{
   mock_reset();
   g_engfuncs.pfnTraceHull = MapTraceHull;
   g_engfuncs.pfnTraceLine = MapTraceLine;
   g_engfuncs.pfnTraceModel = MapTraceModel;
   g_engfuncs.pfnPointContents = MapPointContents;
   g_engfuncs.pfnFindEntityByString = MapFindEntityByString;
   g_engfuncs.pfnEntOffsetOfPEntity = MapEntOffset;
   g_engfuncs.pfnPEntityOfEntOffset = MapEntOfOffset;
   g_engfuncs.pfnServerPrint = MapPrint;

   std::string name = bsp_path;
   name = name.substr(name.find_last_of('/') + 1);
   name = name.substr(0, name.rfind(".bsp"));
   gpGlobals->mapname = MapString(name);
}


static void PrintLinks(void)
{
   static const char *names[JUMP_LINK_TYPES] = { "jump", "gaussjump", "drop", "runjump" };

   for (int type = 0; type < JUMP_LINK_TYPES; type++)
   {
      for (int i = 0; i < jump_tables[type].count; i++)
      {
         const jump_link_t &link = jump_tables[type].links[i];

         printf("%s %d -> %d saving %.0f launch %.0f %.0f %.0f land %.0f %.0f %.0f",
                names[type], link.src, link.dst, JumpLinkSaving(link),
                link.v_launch.x, link.v_launch.y, link.v_launch.z, link.v_land.x, link.v_land.y, link.v_land.z);
         if (link.f_charge > 0.0f)
            printf(" charge %.2f", link.f_charge);
         printf("\n");
      }
   }
}


int main(int argc, char **argv)
{
   float gravity = 800.0f, maxspeed = 320.0f;
   int arg = 1;

   setvbuf(stdout, NULL, _IOLBF, 0);

   for (; arg + 1 < argc && argv[arg][0] == '-'; arg += 2)
   {
      if (strcmp(argv[arg], "--gravity") == 0)
         gravity = atof(argv[arg + 1]);
      else if (strcmp(argv[arg], "--maxspeed") == 0)
         maxspeed = atof(argv[arg + 1]);
      else
         break;
   }

   if (argc - arg != 2 || argv[arg][0] == '-')
   {
      fprintf(stderr, "usage: jump_links [--gravity 800] [--maxspeed 320] map.bsp map.wpt\n");
      return 2;
   }

   if (!MapLoad(argv[arg]))
   {
      fprintf(stderr, "cannot read map %s\n", argv[arg]);
      return 1;
   }

   MapInitEngine(argv[arg]);
   mock_cvar_sv_gravity_val = gravity;
   mock_cvar_sv_maxspeed_val = maxspeed;
   waypoint_path = argv[arg + 1];

   if (!WaypointLoad(NULL) || num_waypoints == 0)
      return 1;

   WaypointAddSpawnObjects();
   while (WaypointSlowFloyds() != -1)
      ;

   num_traces = 0;
   while (!JumpLinksThink(UTIL_GetSecs() + 1.0))
      ;

   PrintLinks();
   printf("Search used %lld traces.\n", num_traces);
   return 0;
}
