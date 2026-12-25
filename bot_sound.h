//
// JK_Botti - be more human!
//
// bot_sound.h
//

#ifndef BOT_SOUND_H
#define BOT_SOUND_H

#define  MAX_WORLD_SOUNDS  1024  // maximum number of sounds handled by the world at one time.

#define SOUNDLIST_EMPTY    -1

#define SOUNDLISTTYPE_FREE 1  // identifiers passed to functions that can operate on either list, to indicate which list to operate on.
#define SOUNDLISTTYPE_ACTIVE  2

#define SOUND_TYPE_WORLD     0
#define SOUND_TYPE_FOOTSTEP  1
#define SOUND_TYPE_GUNFIRE   2
#define SOUND_TYPE_EXPLOSION 3

//=========================================================
// CSound - an instance of a sound in the world.
//=========================================================
class CSound
{
public:
   void  Clear ( void );
   void  Reset ( void );

   Vector     m_vecOrigin;    // sound's location in space
   int     m_iVolume;      // how loud the sound is
   int     m_iType;        // SOUND_TYPE_*
   float   m_flAttenuation;
   edict_t * m_pEdict;
   edict_t * m_pOwner;     // owner player edict (kept separate so tracking does not follow the player)
   int       m_iChannel;
   int       m_iBotOwner;

   float   m_flStartTime;  // when the sound started
   float   m_flExpireTime; // when the sound should be purged from the list
   int     m_iNext;     // index of next sound in this list ( Active or Free )
   int     m_iNextAudible; // temporary link that monsters use to build a list of audible sounds
};

//=========================================================
// CSoundEnt - a single instance of this entity spawns when
// the world spawns. The SoundEnt's job is to update the
// world's Free and Active sound lists.
//=========================================================
class CSoundEnt
{
public:
   void     Spawn( void );
   void     Think( void );
   void     Initialize ( void );

   static void InsertSound ( edict_t * pEdict, int channel, const Vector &vecOrigin, int iVolume, float flDuration, int iBotOwner, int iType = SOUND_TYPE_WORLD, float flAttenuation = ATTN_NORM, edict_t *pOwner = NULL );
   static void FreeSound ( int iSound, int iPrevious );
   static int  ActiveList( void );// return the head of the active list
   static int  FreeList( void );// return the head of the free list
   static CSound* SoundPointerForIndex( int iIndex );// return a pointer for this index in the sound list
   static int  ClientSoundIndex ( edict_t *pClient );
   static CSound*  GetEdictChannelSound( edict_t *pEdict, int iChannel );

   BOOL     IsEmpty( void ) { return m_iActiveSound == SOUNDLIST_EMPTY; }
   int      ISoundsInList ( int iListType );
   int      IAllocSound ( void );

   int      m_iFreeSound;  // index of the first sound in the free sound list
   int      m_iActiveSound; // indes of the first sound in the active sound list
   int      m_cLastActiveSounds; // keeps track of the number of active sounds at the last update. (for diagnostic work)

   BOOL     m_fShowReport; // if true, dump information about free/active sounds.
   BOOL     m_bDebug;
   float    m_nextthink;

private:
   CSound      m_SoundPool[ MAX_WORLD_SOUNDS ];
};

extern CSoundEnt *pSoundEnt;

extern void SaveSound(edict_t * pEdict, const Vector & origin, int volume, int channel, float flDuration, int type = SOUND_TYPE_WORLD, float attenuation = ATTN_NORM, edict_t *pOwner = NULL);
extern void ReleasePlayerSounds(edict_t *pPlayer);

inline qboolean IsCombatSoundType(int type)
{
   return type >= SOUND_TYPE_GUNFIRE;
}

inline float BotSoundPriorityWeight(int type)
{
   switch (type)
   {
      case SOUND_TYPE_EXPLOSION:
      case SOUND_TYPE_GUNFIRE:   return 0.5f;
      case SOUND_TYPE_FOOTSTEP:  return 0.75f;
      default:                   return 1.0f;
   }
}

inline float BotSoundHearDistance(const CSound *pSound, float sensitivity)
{
   if (pSound->m_iVolume <= 0 || sensitivity <= 0.0f)
      return 0.0f;

   float type_scale = 1.0f;
   switch (pSound->m_iType)
   {
      case SOUND_TYPE_EXPLOSION: type_scale = 2.5f; break;
      case SOUND_TYPE_GUNFIRE:   type_scale = 2.0f; break;
      default:                   type_scale = 1.0f; break;
   }

   float attn_scale = 1.0f;
   if (pSound->m_flAttenuation > 0.0f)
   {
      attn_scale = ATTN_NORM / pSound->m_flAttenuation;
      if (attn_scale > 2.0f)
         attn_scale = 2.0f;
      else if (attn_scale < 0.25f)
         attn_scale = 0.25f;
   }
   else if (pSound->m_flAttenuation == 0.0f)
   {
      // ATTN_NONE is louder than any positive attenuation; cap at 2x.
      attn_scale = 2.0f;
   }

   return pSound->m_iVolume * type_scale * attn_scale * sensitivity;
}

#endif
