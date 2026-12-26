#pragma once
//========= Gyro Lean for Half-Life ==========================================//
class CBasePlayer;

void GyroLean_Command(CBasePlayer* pPlayer, float flLean);	// lean from the player's input
void GyroLean_Update(CBasePlayer* pPlayer);					// after moving, before shooting
bool GyroLean_Leaning(CBasePlayer* pPlayer);
// Would this shot hit the body the way it's bent right now?
bool GyroLean_ShotHits(CBasePlayer* pPlayer, const Vector& vecPoint, const Vector& vecDir);
// The leaning body counts as the player.
// What the player throws or fires starts inside that body, so it must pass through it.
void GyroLean_OwnShot(entvars_t* pev);
bool GyroLean_IsBody(CBaseEntity* pEntity);
CBaseEntity* GyroLean_RealTarget(CBaseEntity* pEntity);
