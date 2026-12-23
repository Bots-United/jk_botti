//
// JK_Botti - simple world made of solid boxes for tests that need real traces
//

#ifndef BOX_WORLD_H
#define BOX_WORLD_H

#include "engine_mock.h"

#define MAX_BOXES 32

typedef struct
{
   float mins[3], maxs[3];
} test_box_t;

static test_box_t boxes[MAX_BOXES];
static edict_t *box_edicts[MAX_BOXES];  // entity that the box belongs to
static int num_boxes = 0;

static void add_box(float x1, float y1, float z1, float x2, float y2, float z2)
{
   test_box_t box = { { x1, y1, z1 }, { x2, y2, z2 } };
   boxes[num_boxes++] = box;
}

static void box_world_trace(const float *v1, const float *v2, int fNoMonsters, int hullNumber, edict_t *pentToSkip, TraceResult *ptr)
{
   (void)fNoMonsters;
   float side = (hullNumber == point_hull) ? 0.0f : 16.0f;
   float height = (hullNumber == human_hull) ? 36.0f : (hullNumber == head_hull) ? 18.0f : 0.0f;
   float extent[3] = { side, side, height };

   memset(ptr, 0, sizeof(*ptr));
   ptr->flFraction = 1.0f;

   for (int b = 0; b < num_boxes; b++)
   {
      if (pentToSkip != NULL && box_edicts[b] == pentToSkip)
         continue;

      float enter = -1.0f, leave = 1.0f;
      int axis = -1;
      bool miss = false;

      for (int i = 0; i < 3; i++)
      {
         float lo = boxes[b].mins[i] - extent[i], hi = boxes[b].maxs[i] + extent[i];
         float delta = v2[i] - v1[i];

         if (delta == 0.0f)
         {
            miss = miss || v1[i] <= lo || v1[i] >= hi;
            continue;
         }

         float t1 = (lo - v1[i]) / delta, t2 = (hi - v1[i]) / delta;
         if (t1 > t2) { float t = t1; t1 = t2; t2 = t; }
         if (t1 > enter) { enter = t1; axis = i; }
         if (t2 < leave) leave = t2;
      }

      if (miss || enter >= leave || leave <= 0.0f)
         continue;

      if (enter < 0.0f)
      {
         ptr->fStartSolid = 1;
         ptr->pHit = box_edicts[b];
         ptr->flFraction = 0.0f;
      }
      else if (enter < ptr->flFraction)
      {
         ptr->flFraction = enter;
         ptr->pHit = box_edicts[b];
         ptr->vecPlaneNormal = Vector(0, 0, 0);
         ptr->vecPlaneNormal[axis] = (v2[axis] > v1[axis]) ? -1.0f : 1.0f;
      }
   }

   // stop just before the surface like the engine does
   float length = (Vector(v2) - Vector(v1)).Length();
   if (ptr->flFraction > 0.0f && ptr->flFraction < 1.0f && length > 0.0f)
      ptr->flFraction = (ptr->flFraction * length > 0.03f) ? ptr->flFraction - 0.03f / length : 0.0f;

   for (int i = 0; i < 3; i++)
      ptr->vecEndPos[i] = v1[i] + (v2[i] - v1[i]) * ptr->flFraction;
}

static void box_world_reset(void)
{
   num_boxes = 0;
   memset(box_edicts, 0, sizeof(box_edicts));
   mock_trace_hull_fn = box_world_trace;
   mock_trace_line_fn = box_world_trace;
}

#endif // BOX_WORLD_H
