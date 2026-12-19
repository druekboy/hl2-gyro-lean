//========= Gyro Lean for Half-Life 2 (Mapbase / Source SDK 2013) ============//
//
// Real-world controller roll -> in-game lean.
//
// The controller (Alpakka with Gyro Lean firmware) sends its roll on the two
// triggers: right trigger = lean right, left trigger = lean left. The client
// turns that into a lean angle, tilts the camera and weapon by it, and sends it
// to the server in the user command. Both sides move the eye sideways (peek)
// by the same rule, with a collision trace so you can't peek through walls.
// Shots come from the peeked eye.
//
// Include after cbase.h.
//=============================================================================//
#ifndef GYROLEAN_SHARED_H
#define GYROLEAN_SHARED_H
#ifdef _WIN32
#pragma once
#endif

#ifdef CLIENT_DLL
class C_BasePlayer;
typedef C_BasePlayer GyroLeanPlayer_t;
#else
class CBasePlayer;
typedef CBasePlayer GyroLeanPlayer_t;
#endif

// Lean in degrees (+ = right) -> eye offset from the normal eye position,
// traced against the world so it never goes through walls.
Vector GyroLean_ComputeEyeOffset( GyroLeanPlayer_t *pPlayer, float flLeanDeg );

// The eye offset currently applied to this player (zero for anyone else, in a
// vehicle, dead, or with the lean off).
Vector GyroLean_GetEyeOffset( const GyroLeanPlayer_t *pPlayer );

#ifdef CLIENT_DLL
// Called every frame from the player's view setup: reads the triggers and
// updates the lean and eye offset. Returns the camera roll to add (degrees).
float GyroLean_ClientFrame( C_BasePlayer *pPlayer );
// Current lean to send to the server (degrees).
float GyroLean_ClientLean();
// Roll to add to the weapon model (degrees).
float GyroLean_WeaponRoll();
// Display name for a key in on-screen button prompts (from cfg/glean_prompts.txt).
const char *GyroLean_PromptName( const char *pszKey );
#else
// Called for every user command on the server.
void GyroLean_ServerCommand( CBasePlayer *pPlayer, float flLeanDeg );
// Sideways shift of the player's body at a world height: zero at the hips,
// growing to the full eye offset at eye level (the body bends with the lean).
// Used for where enemies aim and where bullets hit.
Vector GyroLean_BodyOffsetAt( const CBasePlayer *pPlayer, float flWorldZ );
// True when the leaning hit area is switched on (glean_hitbox 1).
bool GyroLean_HitboxEnabled();
#endif

// ---- Aim down sights (glean_ads) -------------------------------------------
// Weapons with no secondary fire (glean_ads_weapons, default pistol and .357)
// aim down the sights while the secondary-fire button is held.
#ifdef CLIENT_DLL
class C_BaseCombatWeapon;
class C_BaseViewModel;
bool GyroAds_WeaponAllowed( const C_BaseCombatWeapon *pWeapon );
// 0 = hip, 1 = fully aimed (eased).
float GyroAds_Fraction();
// Moves the gun model toward the sight position (called from the viewmodel).
void GyroAds_ApplyViewModel( C_BaseViewModel *pVM, const Vector &eyePos, const QAngle &eyeAng, Vector &vmOrigin, QAngle &vmAngles );
// Field of view with the aim zoom applied.
float GyroAds_ZoomFov( float flFov );
#else
class CBaseCombatWeapon;
bool GyroAds_WeaponAllowed( const CBaseCombatWeapon *pWeapon );
// True while this player is aiming down the sights.
bool GyroAds_ServerAiming( const CBasePlayer *pPlayer );
#endif

#endif // GYROLEAN_SHARED_H
