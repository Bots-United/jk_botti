//
// JK_Botti - simple world made of solid boxes for tests that need real traces
//

#ifndef BOX_WORLD_H
#define BOX_WORLD_H

#include "engine_mock.h"

#define MAX_BOXES 32
#define TRACE_EPSILON (1.0f / 32.0f)   // traces stop this far from the surface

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

   if (num_boxes >= MAX_BOXES)
   {
      printf("FAIL\n    more than %d boxes\n", MAX_BOXES);
      exit(1);
   }
   boxes[num_boxes++] = box;
}

// Clips trace with one box, as SV_ClipToLinks does. False when nothing else matters.
static bool box_clip_trace(const float *mins, const float *maxs, edict_t *pent, const float *v1, const float *v2, int hullNumber, TraceResult *ptr)
{
   float side = (hullNumber == point_hull) ? 0.0f : 16.0f;
   float height = (hullNumber == human_hull) ? 36.0f : (hullNumber == head_hull) ? 18.0f : 0.0f;
   float extent[3] = { side, side, height };
   float enter = -1.0f, leave = 1.0f;
   int axis = -1;

   for (int i = 0; i < 3; i++)
   {
      float lo = mins[i] - extent[i], hi = maxs[i] + extent[i];
      float delta = v2[i] - v1[i];

      if (delta == 0.0f)
      {
         if (v1[i] <= lo || v1[i] >= hi)
            return true;
         continue;
      }

      float t1 = (lo - v1[i]) / delta, t2 = (hi - v1[i]) / delta;
      if (t1 > t2) { float t = t1; t1 = t2; t2 = t; }
      if (t1 > enter) { enter = t1; axis = i; }
      if (t2 < leave) leave = t2;
   }

   if (enter >= leave || leave <= 0.0f)
      return true;

   if (enter < 0.0f)
   {
      // surfaces are hit only from outside, so this does not shorten the trace
      ptr->fStartSolid = 1;
      ptr->fAllSolid = (leave >= 1.0f);
      if (ptr->pHit == NULL || ptr->fAllSolid)
         ptr->pHit = pent;
      if (ptr->fAllSolid)
      {
         ptr->flFraction = 1.0f;
         ptr->vecPlaneNormal = Vector(0, 0, 0);
      }
      return !ptr->fAllSolid;
   }

   float fraction = fmaxf(0.0f, enter - TRACE_EPSILON / fabs(v2[axis] - v1[axis]));
   if (fraction < ptr->flFraction)
   {
      ptr->flFraction = fraction;
      ptr->pHit = pent;
      ptr->vecPlaneNormal = Vector(0, 0, 0);
      ptr->vecPlaneNormal[axis] = (v2[axis] > v1[axis]) ? -1.0f : 1.0f;
   }
   return true;
}

static void box_world_trace(const float *v1, const float *v2, int fNoMonsters, int hullNumber, edict_t *pentToSkip, TraceResult *ptr)
{
   (void)fNoMonsters;

   memset(ptr, 0, sizeof(*ptr));
   ptr->flFraction = 1.0f;

   for (int b = 0; b < num_boxes; b++)
   {
      if (pentToSkip != NULL && box_edicts[b] == pentToSkip)
         continue;

      if (!box_clip_trace(boxes[b].mins, boxes[b].maxs, box_edicts[b] ? box_edicts[b] : &mock_edicts[0], v1, v2, hullNumber, ptr))
         break;
   }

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
