//========= Gyro Lean for Half-Life ==========================================//
//
// Server side of the lean. The lean arrives with the player's input (as the roll of
// the view angles). The eyes move sideways with it: shots come from there, and
// enemies see and aim at you there.
//
// Being hit: the engine only knows the player as an upright box. While you lean, a
// second box, owned by the player, stands where the upper body has gone. Your own
// movement and shots ignore it; everything else that hits it hits you. Shots at
// either box are then checked against the bent body, so leaning out exposes
// you and leaning away makes a shot miss.
//
//============================================================================//
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gyrolean.h"
#include "gyrolean_offset.h"

class CGyroLeanBody : public CBaseEntity
{
public:
	void Spawn() override
	{
		pev->classname = MAKE_STRING("gyrolean_body");
		pev->movetype = MOVETYPE_NONE;
		pev->solid = SOLID_NOT;
		pev->takedamage = DAMAGE_YES;
		pev->effects |= EF_NODRAW;
	}
	int ObjectCaps() override { return FCAP_DONT_SAVE; }

	CBaseEntity* Owner() { return pev->owner ? CBaseEntity::Instance(pev->owner) : NULL; }

	int Classify() override { CBaseEntity* p = Owner(); return p ? p->Classify() : CLASS_NONE; }
	int BloodColor() override { CBaseEntity* p = Owner(); return p ? p->BloodColor() : DONT_BLEED; }
	void TraceAttack(entvars_t* pevAttacker, float flDamage, Vector vecDir, TraceResult* ptr, int bitsDamageType) override
	{
		if (CBaseEntity* p = Owner())
			p->TraceAttack(pevAttacker, flDamage, vecDir, ptr, bitsDamageType);
	}
	bool TakeDamage(entvars_t* pevInflictor, entvars_t* pevAttacker, float flDamage, int bitsDamageType) override
	{
		CBaseEntity* p = Owner();
		return p && p->TakeDamage(pevInflictor, pevAttacker, flDamage, bitsDamageType);
	}
};

// The engine lets two things through each other when both are in a group and share none.
// Everything else in Half-Life is in no group.
#define GLEAN_GROUP_BODY (1 << 0)
#define GLEAN_GROUP_OWN (1 << 1)

void GyroLean_OwnShot(entvars_t* pev)
{
	if (pev->owner && (pev->owner->v.flags & FL_CLIENT) != 0)
		pev->groupinfo = GLEAN_GROUP_OWN;
}

LINK_ENTITY_TO_CLASS(gyrolean_body, CGyroLeanBody);

static float s_flLean[MAX_PLAYERS + 1];
static EHANDLE s_hBody[MAX_PLAYERS + 1];

static int Slot(CBasePlayer* pPlayer)
{
	const int i = pPlayer ? pPlayer->entindex() : 0;
	return i >= 1 && i <= MAX_PLAYERS ? i : 0;
}

void GyroLean_Command(CBasePlayer* pPlayer, float flLean)
{
	if (flLean > 180.0f)
		flLean -= 360.0f;
	if (!(fabs(flLean) <= GLEAN_MAX + 1.0f))	// also catches broken numbers
		flLean = 0.0f;
	s_flLean[Slot(pPlayer)] = flLean;
}

#ifndef _WIN32
// Test builds only: shots from all around, at where the head is and at where it was.
static void TestHits(CBasePlayer* pPlayer)
{
	static float s_flNext = 0;
	if (gpGlobals->time < s_flNext)
		return;
	s_flNext = gpGlobals->time + 1.0f;
	const Vector o = pPlayer->pev->origin, eye = o + pPlayer->pev->view_ofs;
	const Vector side = Vector(pPlayer->pev->view_ofs.x, pPlayer->pev->view_ofs.y, 0).Normalize();
	const struct { const char* name; Vector at; } spots[] = {
		{"head now", eye}, {"past the head now", eye + side * 18}, {"old head, far side", Vector(o.x, o.y, eye.z) - side * 10},
		{"chest", (eye + o) * 0.5f}, {"feet", o + Vector(0, 0, pPlayer->pev->mins.z + 6)}, {"beside the feet", o + side * 24 + Vector(0, 0, pPlayer->pev->mins.z + 6)}};
	const Vector fwd(-side.y, side.x, 0);
	for (auto& s : spots)
	{
		char line[128];
		snprintf(line, sizeof(line), "HITS %-20s", s.name);
		for (int k = -1; k <= 1; k += 2)
		{
			TraceResult tr;
			const Vector from = s.at + fwd * (120.0f * k);
			UTIL_TraceLine(from, s.at - fwd * (120.0f * k), dont_ignore_monsters, NULL, &tr);
			CBaseEntity* pHit = tr.pHit ? CBaseEntity::Instance(tr.pHit) : NULL;
			const bool box = GyroLean_RealTarget(pHit) == pPlayer;
			strcat(line, !box ? " clear-miss" : GyroLean_ShotHits(pPlayer, tr.vecEndPos, fwd * -k) ? " HIT" : " bent-miss");
		}
		ALERT(at_console, "%s\n", line);
	}
}
#endif

void GyroLean_Update(CBasePlayer* pPlayer)
{
	const int i = Slot(pPlayer);
	if (0 == i)
		return;

	Vector vecOffset(0, 0, 0);
	if (pPlayer->IsAlive() && 0 == pPlayer->pev->iuser1 && pPlayer->pev->movetype != MOVETYPE_NOCLIP)
	{
		const Vector vecEye = pPlayer->pev->origin + Vector(0, 0, pPlayer->pev->view_ofs.z);
		edict_t* pent = pPlayer->edict();
		vecOffset = GyroLean_EyeOffset(vecEye, pPlayer->pev->v_angle.y, s_flLean[i], [pent](const Vector& a, const Vector& b)
			{
				TraceResult tr;
				UTIL_TraceLine(a, b, ignore_monsters, pent, &tr);
				return 0 != tr.fStartSolid ? 1.0f : tr.flFraction;	// start inside a wall: that line says nothing
			});
	}

	// Everything that asks where the player's eyes are adds view_ofs. Its height
	// belongs to the movement code (crouching), so only the sideways part goes in.
	if (pPlayer->IsAlive())
	{
		pPlayer->pev->view_ofs.x = vecOffset.x;
		pPlayer->pev->view_ofs.y = vecOffset.y;
	}

	CBaseEntity* pBody = s_hBody[i];
	if (vecOffset.Length2D() < 1.0f)
	{
		if (pBody && pBody->pev->solid != SOLID_NOT)
		{
			pBody->pev->solid = SOLID_NOT;
			UTIL_SetOrigin(pBody->pev, pBody->pev->origin);
		}
		return;
	}
	if (!pBody || pBody->pev->owner != pPlayer->edict())
	{
		pBody = CBaseEntity::Create("gyrolean_body", pPlayer->pev->origin, g_vecZero, pPlayer->edict());
		if (!pBody)
			return;
		pBody->pev->groupinfo = GLEAN_GROUP_BODY;
		s_hBody[i] = pBody;
	}
	// Upper body only, from the hips up.
	const float flFeet = pPlayer->pev->mins.z, flEye = pPlayer->pev->view_ofs.z - flFeet;
	const Vector vecMins(-16, -16, flFeet + flEye * GLEAN_PIVOT), vecMaxs(16, 16, pPlayer->pev->maxs.z);
	pBody->pev->solid = SOLID_BBOX;
	if (pBody->pev->mins != vecMins || pBody->pev->maxs != vecMaxs)
		UTIL_SetSize(pBody->pev, vecMins, vecMaxs);
	UTIL_SetOrigin(pBody->pev, pPlayer->pev->origin + vecOffset);
#ifndef _WIN32
	if (getenv("GLEAN_TESTHITS"))
		TestHits(pPlayer);
#endif
}

bool GyroLean_Leaning(CBasePlayer* pPlayer)
{
	return pPlayer && (pPlayer->pev->view_ofs.x != 0.0f || pPlayer->pev->view_ofs.y != 0.0f);
}

bool GyroLean_ShotHits(CBasePlayer* pPlayer, const Vector& vecPoint, const Vector& vecDir)
{
	if (!GyroLean_Leaning(pPlayer) || vecDir.Length() < 0.5f)
		return true;
	const entvars_t* p = pPlayer->pev;
	const Vector vecLean(p->view_ofs.x, p->view_ofs.y, 0);
	const float flEye = p->view_ofs.z - p->mins.z, flPivot = flEye * GLEAN_PIVOT;
	if (flEye < 4.0f)
		return true;
	// Follow the shot through the space around the player and see if it touches the
	// body, which is upright to the hips and then bends over with the lean.
	for (float d = -8.0f; d <= 88.0f; d += 2.0f)
	{
		const Vector v = vecPoint + vecDir * d - p->origin;
		if (v.z < p->mins.z || v.z > p->maxs.z)
			continue;
		float t = (v.z - p->mins.z - flPivot) / (flEye - flPivot);
		t = t < 0.0f ? 0.0f : t > 1.3f ? 1.3f : t;
		if (fabs(v.x - vecLean.x * t) <= 16.0f && fabs(v.y - vecLean.y * t) <= 16.0f)
			return true;
	}
	return false;
}

bool GyroLean_IsBody(CBaseEntity* pEntity)
{
	return pEntity && FClassnameIs(pEntity->pev, "gyrolean_body");
}

CBaseEntity* GyroLean_RealTarget(CBaseEntity* pEntity)
{
	return GyroLean_IsBody(pEntity) && pEntity->pev->owner ? CBaseEntity::Instance(pEntity->pev->owner) : pEntity;
}
