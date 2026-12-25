//
// JK_Botti - tests for tools/jump_links.cpp
//
// Writes small map and waypoint files and runs the tool on them.
//

#include <unistd.h>

#define main jump_links_main
#include "../tools/jump_links.cpp"
#undef main

#include "test_common.h"

typedef struct { float mins[3], maxs[3]; } map_box_t;

typedef struct
{
   std::vector<bsp_plane_t> planes;
   std::vector<bsp_node_t> nodes;
   std::vector<bsp_clipnode_t> clipnodes;
   std::vector<bsp_leaf_t> leafs;
   std::vector<bsp_model_t> models;
   std::string entities;
} map_file_t;

enum { LEAF_SOLID, LEAF_EMPTY, LEAF_WATER };

static map_file_t map_file;
static char test_dir[] = "/tmp/jk_botti_links_XXXXXX";
static std::string output;


static int add_box_planes(const map_box_t &box, const float *extent, bool is_clip, int inside, int outside)
{
   const int first = is_clip ? map_file.clipnodes.size() : map_file.nodes.size();

   for (int i = 0; i < 6; i++)
   {
      const int axis = i / 2, is_max = i % 2;
      bsp_plane_t plane = { { 0, 0, 0 }, is_max ? box.maxs[axis] + extent[axis] : box.mins[axis] - extent[axis], axis };
      short next = (i < 5) ? first + i + 1 : inside;
      plane.normal[axis] = 1;

      bsp_node_t node;
      memset(&node, 0, sizeof(node));
      node.plane = map_file.planes.size();
      node.children[is_max] = next;
      node.children[!is_max] = outside;
      bsp_clipnode_t clipnode = { node.plane, { node.children[0], node.children[1] } };

      map_file.planes.push_back(plane);
      if (is_clip)
         map_file.clipnodes.push_back(clipnode);
      else
         map_file.nodes.push_back(node);
   }

   return first;
}


// Boxes of one model, place outside of a box is looked for in the next one.
static void add_model(const std::vector<map_box_t> &boxes, int leaf = LEAF_SOLID)
{
   static const float extents[4][3] = { { 0, 0, 0 }, { 16, 16, 36 }, { 32, 32, 32 }, { 16, 16, 18 } };
   bsp_model_t model;

   memset(&model, 0, sizeof(model));
   for (int i = 0; i < 3; i++)
   {
      model.mins[i] = boxes[0].mins[i];
      model.maxs[i] = boxes[0].maxs[i];
   }

   for (int hull = 0; hull < 4; hull++)
   {
      int next = hull ? CONTENTS_EMPTY : -1 - LEAF_EMPTY;
      for (size_t i = 0; i < boxes.size(); i++)
         next = add_box_planes(boxes[i], extents[hull], hull != 0, hull ? CONTENTS_SOLID : -1 - leaf, next);
      model.headnode[hull] = next;
   }

   map_file.models.push_back(model);
}


static std::string test_path(const char *name)
{
   return std::string(test_dir) + "/" + name;
}


template <typename T> static void write_lump(FILE *file, bsp_header_t &header, int lump, const T *items, size_t count)
{
   header.lumps[lump].offset = ftell(file);
   header.lumps[lump].length = count * sizeof(T);
   fwrite(items, sizeof(T), count, file);
}


static void write_map(int version = BSP_VERSION)
{
   FILE *file = fopen(test_path("test.bsp").c_str(), "wb");
   bsp_header_t header;

   memset(&header, 0, sizeof(header));
   header.version = version;
   fwrite(&header, sizeof(header), 1, file);
   write_lump(file, header, BSP_PLANES, &map_file.planes[0], map_file.planes.size());
   write_lump(file, header, BSP_NODES, &map_file.nodes[0], map_file.nodes.size());
   write_lump(file, header, BSP_CLIPNODES, &map_file.clipnodes[0], map_file.clipnodes.size());
   write_lump(file, header, BSP_LEAFS, &map_file.leafs[0], map_file.leafs.size());
   write_lump(file, header, BSP_MODELS, &map_file.models[0], map_file.models.size());
   write_lump(file, header, BSP_ENTITIES, map_file.entities.data(), map_file.entities.size());
   rewind(file);
   fwrite(&header, sizeof(header), 1, file);
   fclose(file);
}


// Way around the gap is over waypoints 2 - 6.
static void write_waypoints(float gap)
{
   const float places[][2] = { { -100, 0 }, { gap + 100, 0 }, { -100, -380 }, { -100, -760 }, { gap / 2, -760 }, { gap + 100, -760 }, { gap + 100, -380 } };
   const short order[] = { 0, 2, 3, 4, 5, 6, 1 };
   const int count = ARRAYSIZE(places);
   WAYPOINT_HDR header;

   memset(&header, 0, sizeof(header));
   safe_strcopy(header.filetype, sizeof(header.filetype), WAYPOINT_MAGIC);
   header.waypoint_file_version = WAYPOINT_VERSION;
   header.waypoint_file_subversion = WPF_SUBVERSION_1_10;
   header.number_of_waypoints = count;
   safe_strcopy(header.mapname, sizeof(header.mapname), "test");

   gzFile file = gzopen(test_path("test.wpt").c_str(), "wb");
   gzwrite(file, &header, sizeof(header));

   for (int i = 0; i < count; i++)
   {
      WAYPOINT waypoint;
      memset(&waypoint, 0, sizeof(waypoint));
      waypoint.origin = Vector(places[i][0], places[i][1], 36);
      gzwrite(file, &waypoint, sizeof(waypoint));
   }

   for (short i = 0; i < count; i++)
   {
      std::vector<short> next;
      for (int k = 0; k < count; k++)
      {
         if (order[k] == i && k > 0)
            next.push_back(order[k - 1]);
         if (order[k] == i && k + 1 < count)
            next.push_back(order[k + 1]);
      }

      short num = next.size();
      gzwrite(file, &num, sizeof(num));
      gzwrite(file, &next[0], num * sizeof(short));
   }

   gzclose(file);
}


static void setup_map(float gap)
{
   const map_box_t boxes[] = { { { -600, -300, -64 }, { 0, 300, 0 } }, { { gap, -300, -64 }, { gap + 600, 300, 0 } },
                               { { -2000, -2000, -1000 }, { 4000, 2000, -900 } } };
   const bsp_leaf_t leafs[] = { { CONTENTS_SOLID, "" }, { CONTENTS_EMPTY, "" }, { CONTENTS_WATER, "" } };

   map_file = map_file_t();
   map_file.leafs.assign(leafs, leafs + ARRAYSIZE(leafs));
   map_file.entities = "{\n\"classname\" \"worldspawn\"\n}\n";
   add_model(std::vector<map_box_t>(boxes, boxes + ARRAYSIZE(boxes)));
   write_waypoints(gap);
}


static void add_entity(const char *classname, const char *keyvalues, const map_box_t &box, int leaf = LEAF_SOLID)
{
   char text[512];

   safevoid_snprintf(text, sizeof(text), "{\n\"classname\" \"%s\"\n\"model\" \"*%d\"\n%s}\n", classname, (int)map_file.models.size(), keyvalues);
   map_file.entities += text;
   add_model(std::vector<map_box_t>(1, box), leaf);
}


static int run_tool(std::vector<std::string> arguments)
{
   const std::string path = test_path("output");
   std::vector<char *> argv;
   char buffer[4096];
   size_t count;

   arguments.insert(arguments.begin(), "jump_links");
   for (size_t i = 0; i < arguments.size(); i++)
      argv.push_back(&arguments[i][0]);

   fflush(stdout);
   fflush(stderr);
   int old_stdout = dup(1), old_stderr = dup(2);
   int fd = open(path.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0600);
   dup2(fd, 1);
   dup2(fd, 2);
   close(fd);

   int status = jump_links_main(argv.size(), &argv[0]);

   fflush(stdout);
   fflush(stderr);
   dup2(old_stdout, 1);
   dup2(old_stderr, 2);
   close(old_stdout);
   close(old_stderr);

   output.clear();
   FILE *file = fopen(path.c_str(), "rb");
   while ((count = fread(buffer, 1, sizeof(buffer), file)) > 0)
      output.append(buffer, count);
   fclose(file);

   return status;
}


static int run_map(const char *option = NULL, const char *value = NULL)
{
   std::vector<std::string> arguments;

   write_map();
   if (option != NULL)
   {
      arguments.push_back(option);
      arguments.push_back(value);
   }
   arguments.push_back(test_path("test.bsp"));
   arguments.push_back(test_path("test.wpt"));
   return run_tool(arguments);
}


static bool has_output(const char *text)
{
   return output.find(text) != std::string::npos;
}


static Vector hull_end(const Vector &v1, const Vector &v2, int hull)
{
   TraceResult tr;

   UTIL_TraceHull(v1, v2, ignore_monsters, hull, NULL, &tr);
   return tr.vecEndPos;
}


static int test_links(void)
{
   TEST("jump_links: long jump over gap");
   setup_map(300);
   ASSERT_INT(run_map(), 0);
   ASSERT_TRUE(has_output("Found 2 places for long jump"));
   ASSERT_TRUE(has_output("\njump 0 -> 1 saving "));
   ASSERT_TRUE(has_output("\njump 1 -> 0 saving "));
   ASSERT_TRUE(has_output("Search used "));
   PASS();

   TEST("jump_links: normal jump over narrow gap");
   setup_map(120);
   ASSERT_INT(run_map(), 0);
   ASSERT_TRUE(has_output("\nrunjump 0 -> 1 saving "));
   PASS();

   TEST("jump_links: brush without hull for players");
   {
      setup_map(300);
      bsp_model_t model = map_file.models[0];
      model.headnode[1] = model.headnode[2] = model.headnode[3] = map_file.clipnodes.size();
      map_file.models.push_back(model);
      map_file.entities += "{\n\"classname\" \"func_wall\"\n\"model\" \"*1\"\n}\n";
      write_map();
      std::vector<std::string> arguments;
      arguments.push_back(test_path("test.bsp"));
      arguments.push_back(test_path("test.wpt"));
      ASSERT_INT(run_tool(arguments), 0);
      ASSERT_TRUE(has_output("jump 0 -> 1"));
   }
   PASS();

   TEST("jump_links: options");
   ASSERT_INT(run_map("--gravity", "2000"), 0);
   ASSERT_TRUE(has_output("Found 0 places for long jump"));
   ASSERT_INT(run_map("--maxspeed", "270"), 0);
   ASSERT_FLOAT(CVAR_GET_FLOAT("sv_maxspeed"), 270);
   ASSERT_FLOAT(CVAR_GET_FLOAT("sv_other"), 0);
   PASS();

   TEST("jump_links: gauss jump up");
   setup_map(100);
   map_file.models.clear();
   {
      const map_box_t boxes[] = { { { -600, -300, -64 }, { 0, 300, 0 } }, { { 100, -300, -64 }, { 700, 300, 300 } } };
      add_model(std::vector<map_box_t>(boxes, boxes + ARRAYSIZE(boxes)));
   }
   write_map();
   {
      gzFile file = gzopen(test_path("test.wpt").c_str(), "rb");
      std::vector<char> data(65536);
      data.resize(gzread(file, &data[0], data.size()));
      gzclose(file);
      ((WAYPOINT *)&data[sizeof(WAYPOINT_HDR)])[1].origin.z = 336;
      ((WAYPOINT *)&data[sizeof(WAYPOINT_HDR)])[6].origin.z = 336;
      ((WAYPOINT *)&data[sizeof(WAYPOINT_HDR)])[5].origin.z = 236;
      file = gzopen(test_path("test.wpt").c_str(), "wb");
      gzwrite(file, &data[0], data.size());
      gzclose(file);
   }
   ASSERT_INT(run_map(), 0);
   ASSERT_TRUE(has_output("\ngaussjump 0 -> 1 saving "));
   ASSERT_TRUE(has_output(" charge "));
   PASS();

   return 0;
}


static int test_traces(void)
{
   TEST("jump_links: traces stop at world");
   setup_map(300);
   ASSERT_INT(run_map(), 0);
   ASSERT_VEC(hull_end(Vector(-100, 0, 100), Vector(-100, 0, -100), human_hull), -100, 0, 36.03125f);
   ASSERT_VEC(hull_end(Vector(-100, 0, 100), Vector(-100, 0, -100), head_hull), -100, 0, 18.03125f);
   ASSERT_VEC(hull_end(Vector(-100, 0, 100), Vector(-100, 0, -100), point_hull), -100, 0, 0.03125f);
   ASSERT_VEC(hull_end(Vector(150, 0, 0), Vector(-150, 0, 0), human_hull), 16.03125f, 0, 0);
   ASSERT_VEC(hull_end(Vector(-100, 0, 100), Vector(-100, 0, 200), human_hull), -100, 0, 200);
   {
      TraceResult tr;
      UTIL_TraceHull(Vector(-100, 0, 100), Vector(-100, 0, -100), ignore_monsters, human_hull, NULL, &tr);
      ASSERT_FLOAT(tr.vecPlaneNormal.z, 1);
      ASSERT_PTR_EQ(tr.pHit, &map_edicts[0]);
      UTIL_TraceHull(Vector(-100, 0, 10), Vector(-100, 0, 200), ignore_monsters, human_hull, NULL, &tr);
      ASSERT_INT(tr.fStartSolid, TRUE);
      ASSERT_INT(tr.fAllSolid, FALSE);
      ASSERT_VEC(tr.vecEndPos, -100, 0, 10);
      UTIL_TraceHull(Vector(-100, 0, 10), Vector(-100, 0, 20), ignore_monsters, human_hull, NULL, &tr);
      ASSERT_INT(tr.fAllSolid, TRUE);
      UTIL_TraceLine(Vector(-100, 0, 100), Vector(-100, 0, -100), ignore_monsters, NULL, &tr);
      ASSERT_FLOAT_NEAR(tr.vecEndPos.z, 0.03125f, 0.001f);
   }
   ASSERT_INT(POINT_CONTENTS(Vector(-100, 0, -10)), CONTENTS_SOLID);
   ASSERT_INT(POINT_CONTENTS(Vector(-100, 0, 10)), CONTENTS_EMPTY);
   PASS();

   TEST("jump_links: entities that are solid");
   {
      static const struct { const char *classname, *keyvalues; float top; } entities[] = {
         { "func_wall", "", 80 },
         { "func_wall_toggle", "", 80 },
         { "func_wall_toggle", "\"spawnflags\" \"1\"\n", 0 },
         { "func_illusionary", "", 0 },
         { "func_door", "\"skin\" \"-3\"\n", 0 },
         { "func_door", "\"spawnflags\" \"1\"\n\"angle\" \"-1\"\n\"lip\" \"8\"\n", 80 + 38 - 8 },
         { "func_door", "\"spawnflags\" \"1\"\n\"angle\" \"-2\"\n\"lip\" \"8\"\n", 80 - 38 + 8 },
         { "func_door", "\"spawnflags\" \"1\"\n\"angle\" \"90\"\n", 0 },
         { "func_plat", "\"height\" \"20\"\n", 60 },
         { "func_platrot", "", 80 - 40 + 8 },
         { "func_plat", "\"targetname\" \"lift\"\n\"height\" \"20\"\n", 80 },
         { "func_train", "\"target\" \"corner\"\n", 50 + 20 },
         { "func_tracktrain", "\"target\" \"track\"\n\"height\" \"4\"\n", 80 + 50 + 4 },
         { "func_train", "\"target\" \"missing\"\n", 80 },
         { "func_unknown", "", 0 },
      };
      const map_box_t box = { { -120, -20, 40 }, { -80, 20, 80 } };

      for (unsigned int i = 0; i < ARRAYSIZE(entities); i++)
      {
         setup_map(300);
         add_entity(entities[i].classname, entities[i].keyvalues, box);
         map_file.entities += "{\n\"classname\" \"path_corner\"\n\"targetname\" \"corner\"\n\"origin\" \"-100 0 50\"\n}\n"
                              "{\n\"classname\" \"path_track\"\n\"targetname\" \"track\"\n\"origin\" \"0 0 50\"\n}\n";
         ASSERT_INT(run_map(), 0);
         ASSERT_FLOAT_NEAR(hull_end(Vector(-100, 0, 300), Vector(-100, 0, -100), point_hull).z, entities[i].top, 0.1f);
      }
   }
   PASS();

   TEST("jump_links: direction of doors that start open");
   {
      static const struct { const char *keyvalues; float x, y, z; } doors[] = {
         { "", 30, 0, 0 },
         { "\"angle\" \"90\"\n", 0, 30, 0 },
         { "\"angle\" \"-1\"\n", 0, 0, 30 },
         { "\"angle\" \"-2\"\n", 0, 0, -30 },
         { "\"angle\" \"-90\"\n", 0, 0, -30 },
         { "\"angles\" \"0 90 0\"\n", 0, 30, 0 },
         { "\"angles\" \"0 180 0\"\n", -30, 0, 0 },
         { "\"angles\" \"-90 0 0\"\n", 0, 0, 30 },
         { "\"angles\" \"90 0 0\"\n", 0, 0, -30 },
         { "\"angles\" \"0 -1 0\"\n", 0, 0, 30 },
         { "\"angles\" \"0 -2 0\"\n", 0, 0, -30 },
         { "\"angle\" \"90\"\n\"angles\" \"0 180 0\"\n", -30, 0, 0 },
         { "\"angles\" \"0 180 0\"\n\"angle\" \"90\"\n", 0, 30, 0 },
      };
      const map_box_t box = { { -120, -20, 40 }, { -80, 20, 80 } };

      for (unsigned int i = 0; i < ARRAYSIZE(doors); i++)
      {
         setup_map(300);
         add_entity("func_door", (std::string("\"spawnflags\" \"1\"\n\"lip\" \"8\"\n") + doors[i].keyvalues).c_str(), box);
         ASSERT_INT(run_map(), 0);
         ASSERT_FLOAT_NEAR(map_edicts[1].v.origin.x, doors[i].x, 0.01f);
         ASSERT_FLOAT_NEAR(map_edicts[1].v.origin.y, doors[i].y, 0.01f);
         ASSERT_FLOAT_NEAR(map_edicts[1].v.origin.z, doors[i].z, 0.01f);
      }
   }
   PASS();

   TEST("jump_links: names of brush models");
   {
      static const struct { const char *name; int index; } models[] = {
         { "*1", 1 }, { "*0", -1 }, { "*2", -1 }, { "*-1", -1 }, { "*", -1 }, { "*foo", -1 }, { "*1foo", -1 }, { "models/w_crowbar.mdl", -1 } };
      const map_box_t box = { { -120, -20, 40 }, { -80, 20, 80 } };

      for (unsigned int i = 0; i < ARRAYSIZE(models); i++)
      {
         setup_map(300);
         add_model(std::vector<map_box_t>(1, box));
         map_file.entities += std::string("{\n\"classname\" \"func_wall\"\n\"model\" \"") + models[i].name + "\"\n}\n";
         ASSERT_INT(run_map(), 0);
         ASSERT_INT(map_model_of[1], models[i].index);
      }
   }
   PASS();

   TEST("jump_links: ladder without brush model");
   {
      static const char *const models[] = { "", "\"model\" \"models/ladder.mdl\"\n", "\"model\" \"*99\"\n" };

      for (unsigned int i = 0; i < ARRAYSIZE(models); i++)
      {
         setup_map(300);
         map_file.entities += std::string("{\n\"classname\" \"func_ladder\"\n\"origin\" \"-300 200 40\"\n") + models[i] + "}\n";
         ASSERT_INT(run_map(), 0);
         ASSERT_TRUE(has_output("jump 0 -> 1"));
         for (int hull = 0; hull < 4; hull++)
         {
            TraceResult tr;

            g_engfuncs.pfnTraceModel(Vector(-400, 200, 240), Vector(-400, 200, -60), hull, &map_edicts[1], &tr);
            ASSERT_FLOAT(tr.flFraction, 1);
            ASSERT_INT(tr.fStartSolid, FALSE);
            ASSERT_PTR_NULL(tr.pHit);
            ASSERT_VEC(tr.vecEndPos, -400, 200, -60);
         }
      }
   }
   PASS();

   TEST("jump_links: trace skips entity and traces only model");
   setup_map(300);
   {
      const map_box_t box = { { -120, -20, 40 }, { -80, 20, 80 } };
      TraceResult tr;

      add_entity("func_wall", "", box);
      ASSERT_INT(run_map(), 0);
      edict_t *pWall = UTIL_FindEntityByClassname(NULL, "func_wall");
      ASSERT_PTR_EQ(pWall, &map_edicts[1]);
      ASSERT_PTR_NULL(UTIL_FindEntityByClassname(pWall, "func_wall"));
      ASSERT_INT(OFFSET(pWall), (int)sizeof(edict_t));
      ASSERT_INT(OFFSET((const edict_t *)NULL), 0);
      ASSERT_PTR_EQ(g_engfuncs.pfnPEntityOfEntOffset(sizeof(edict_t)), pWall);
      UTIL_TraceHull(Vector(-100, 0, 300), Vector(-100, 0, -100), ignore_monsters, point_hull, pWall, &tr);
      ASSERT_PTR_EQ(tr.pHit, &map_edicts[0]);
      g_engfuncs.pfnTraceModel(Vector(-100, 0, 300), Vector(-100, 0, -100), point_hull, pWall, &tr);
      ASSERT_PTR_EQ(tr.pHit, pWall);
      ASSERT_FLOAT_NEAR(tr.vecEndPos.z, 80, 0.1f);
   }
   PASS();

   TEST("jump_links: water and ladder contents");
   setup_map(300);
   {
      const map_box_t water = { { -120, -20, 40 }, { -80, 20, 80 } }, ladder = { { -220, -20, 0 }, { -200, 20, 80 } };

      add_entity("func_water", "\"skin\" \"-3\"\n", water);
      add_entity("func_ladder", "", ladder);
      ASSERT_INT(run_map(), 0);
      ASSERT_INT(POINT_CONTENTS(Vector(-100, 0, 60)), CONTENTS_WATER);
      ASSERT_INT(POINT_CONTENTS(Vector(-100, 0, 90)), CONTENTS_EMPTY);
      ASSERT_INT(POINT_CONTENTS(Vector(-210, 0, 60)), CONTENTS_LADDER);
      ASSERT_VEC(hull_end(Vector(-100, 0, 100), Vector(-100, 0, -100), human_hull), -100, 0, 36.03125f);
      map_file.leafs[LEAF_EMPTY].contents = BSP_CURRENT_FIRST;
      ASSERT_INT(run_map(), 0);
      ASSERT_INT(POINT_CONTENTS(Vector(-100, 0, 90)), CONTENTS_WATER);
   }
   PASS();

   return 0;
}


static int test_hazards(void)
{
   const map_box_t box = { { 140, -300, -64 }, { 160, 300, 200 } };

   TEST("jump_links: hazards on the way");
   setup_map(300);
   add_entity("trigger_hurt", "", box);
   ASSERT_INT(run_map(), 0);
   ASSERT_TRUE(has_output("Found 0 places for long jump"));

   setup_map(300);
   add_entity("trigger_hurt", "\"spawnflags\" \"2\"\n", box);
   ASSERT_INT(run_map(), 0);
   ASSERT_TRUE(has_output("Found 2 places for long jump"));
   PASS();

   return 0;
}


static int test_errors(void)
{
   std::vector<std::string> arguments;

   TEST("jump_links: wrong arguments");
   ASSERT_INT(run_tool(arguments), 2);
   ASSERT_TRUE(has_output("usage:"));
   arguments.push_back("--unknown");
   arguments.push_back("1");
   ASSERT_INT(run_tool(arguments), 2);
   PASS();

   TEST("jump_links: files that cannot be read");
   setup_map(300);
   write_map(29);
   arguments.clear();
   arguments.push_back(test_path("test.bsp"));
   arguments.push_back(test_path("test.wpt"));
   ASSERT_INT(run_tool(arguments), 1);
   ASSERT_TRUE(has_output("cannot read map"));

   map_file.entities.clear();
   write_map();
   ASSERT_INT(run_tool(arguments), 1);

   for (int i = 0; i < 10; i++)
   {
      setup_map(300);
      if (i == 0)
         map_file.nodes[0].children[0] = -1000;    // leaf
      else if (i == 1)
         map_file.nodes[0].children[1] = 0;        // endless
      else if (i == 2)
         map_file.clipnodes[0].children[0] = 1000;
      else if (i == 3)
         map_file.clipnodes[0].children[1] = 0;
      else if (i == 4)
         map_file.planes.resize(1);
      else if (i < 8)
         map_file.models[0].headnode[i - 4] = 1000;
      else if (i == 8)
         map_file.leafs[LEAF_EMPTY].contents = 0;
      else
      {
         // tree that is only deep
         bsp_clipnode_t node = map_file.clipnodes[0];
         for (int k = 0; k < 20000; k++)
         {
            node.children[0] = map_file.models[0].headnode[3];
            node.children[1] = CONTENTS_EMPTY;
            map_file.models[0].headnode[3] = map_file.clipnodes.size();
            map_file.clipnodes.push_back(node);
         }
      }
      write_map();
      ASSERT_INT(run_tool(arguments), 1);
      ASSERT_TRUE(has_output("cannot read map"));
   }

   setup_map(300);
   write_map();
   ASSERT_INT(truncate(arguments[0].c_str(), 300), 0);
   ASSERT_INT(run_tool(arguments), 1);
   arguments[0] = test_path("missing.bsp");
   ASSERT_INT(run_tool(arguments), 1);

   write_map();
   arguments[0] = test_path("test.bsp");
   arguments[1] = test_path("missing.wpt");
   ASSERT_INT(run_tool(arguments), 1);
   ASSERT_TRUE(has_output("not found"));
   PASS();

   return 0;
}


int main(void)
{
   int failed = 0;

   printf("=== tools/jump_links.cpp tests ===\n\n");

   if (mkdtemp(test_dir) == NULL)
      return 1;

   failed |= test_links();
   failed |= test_traces();
   failed |= test_hazards();
   failed |= test_errors();

   static const char *const names[] = { "test.bsp", "test.wpt", "output" };
   for (unsigned int i = 0; i < ARRAYSIZE(names); i++)
      unlink(test_path(names[i]).c_str());
   rmdir(test_dir);

   printf("\n%d/%d tests passed\n", tests_passed, tests_run);
   return failed;
}
