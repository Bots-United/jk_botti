//
// JK_Botti - be more human!
//
// util.h
//

#ifndef UTIL_H
#define UTIL_H

inline int UTIL_IsStringEmpty(const char *str)
{
   return str[0] == '\0';
}

// Read one text line without its LF or CRLF. The part that does not fit is skipped.
inline qboolean UTIL_ReadLine(FILE *fp, char *line, int sizeof_line)
{
   int ch;
   int len = 0;

   while ((ch = fgetc(fp)) != EOF && ch != '\n')
   {
      if (len < sizeof_line - 1)
         line[len++] = ch;
   }

   if (len > 0 && line[len-1] == '\r')
      len--;
   line[len] = 0;

   return ch != EOF || len > 0;
}

void null_terminate_buffer(char *buf, const size_t maxlen);

double UTIL_GetSecs(void);

float UTIL_WrapAngle(float angle);
Vector UTIL_WrapAngles(const Vector & angles);

Vector UTIL_AnglesToForward(const Vector &angles);
Vector UTIL_AnglesToRight(const Vector &angles);
void UTIL_MakeVectorsPrivate( const Vector &angles, Vector &v_forward, Vector &v_right, Vector &v_up );
Vector UTIL_VecToAngles(const Vector &forward);

int UTIL_GetBotIndex(const edict_t *pEdict);
bot_t *UTIL_GetBotPointer(const edict_t *pEdict);

Vector UTIL_AdjustOriginWithExtent(bot_t &pBot, const Vector & v_target_origin, edict_t *pTarget);

void fast_random_seed(unsigned int seed);
int RANDOM_LONG2(int lLow, int lHigh);
float RANDOM_FLOAT2(float flLow, float flHigh);

void ClientPrint( edict_t *pEdict, int msg_dest, const char *msg_name);
void UTIL_HostSay( edict_t *pEntity, int teamonly, char *message );
char* UTIL_GetTeam(edict_t *pEntity, char *teamstr, size_t slen);
void UTIL_SetTeamModelMapping(const char *teamname, const char *model_list);
void UTIL_ClearTeamModelMapping(void);
int UTIL_GetTeamModelMappingCount(void);

qboolean FInShootCone( const Vector & Origin, edict_t *pEdict, float distance, float target_radius, float min_angle);
qboolean FVisible( const Vector &vecOrigin, edict_t *pEdict, edict_t ** pHit);
qboolean FVisibleEnemy( const Vector &vecOrigin, edict_t *pEdict, edict_t *pEnemy );

void UTIL_BuildFileName_N(char *filename, int size, char *arg1, char *arg2);
void GetGameDir (char *game_dir);

void UTIL_ConsolePrintf( const char *fmt, ... );
void UTIL_AssertConsolePrintf(const char *file, const char *str, int line);
char* UTIL_VarArgs2( char * string, size_t strlen, char *format, ... );

void UTIL_DrawBeam(edict_t *pEnemy, const Vector &start, const Vector &end, int width, int noise, int red, int green, int blue, int brightness, int speed);

int UTIL_GetClientCount(void);
int UTIL_GetBotCount(void);

int UTIL_PickRandomBot(void);

breakable_list_t * UTIL_FindBreakable(breakable_list_t * pbreakable);
breakable_list_t * UTIL_LookupBreakable(edict_t *pEdict);
void UTIL_FreeFuncBreakables(void);
void UTIL_UpdateFuncBreakable(edict_t *pEdict, const char * setting, const char * value);
void UTIL_FreeDoors(void);
void UTIL_AddDoor(edict_t *pDoor);
qboolean UTIL_IsDoorClosed(edict_t *pDoor);

void SaveAliveStatus(edict_t * pPlayer);
float UTIL_GetTimeSinceRespawn(edict_t * pPlayer);

void CheckPlayerChatProtection(edict_t * pPlayer);
qboolean IsPlayerChatProtected(edict_t * pPlayer);

Vector VecBModelOrigin(edict_t *pEdict);
qboolean UTIL_IsOnWay(edict_t *pent, const Vector &v_src, const Vector &v_dest, int hull);

qboolean IsAlive(const edict_t *pEdict);

qboolean FInViewCone(const Vector & Origin, edict_t *pEdict);

// SSE-friendly cos. For compile-time constants, __builtin_cos lets the
// compiler constant-fold. For runtime values, dispatches to fcos_sse
// (polynomial, avoids x87/SSE transition) or libm cos.
double fcos_runtime(double x);

inline double fcos(double x)
{
   if (__builtin_constant_p(x))
      return __builtin_cos(x);
   return fcos_runtime(x);
}

// SSE-friendly atan2. Dispatches to polynomial atan2 (SSE builds)
// or libm atan2 (non-SSE builds).
double fatan2(double y, double x);

#endif
