//========= Gyro Lean for Half-Life ==========================================//
//
// Client side: controller roll (sent on the triggers) -> lean, right stick -> neck.
// Same behaviour and settings as Gyro Lean for Half-Life 2; see there for the story
// behind the filters. Settings start with glean_ (type "cvarlist glean").
//
//============================================================================//
#include <cstdio>
#include <cstdlib>
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "ref_params.h"
#include "event_api.h"
#include "pm_defs.h"
#include "pmtrace.h"
#include "pm_shared.h"
#include "triangleapi.h"
#include "com_model.h"
#include "gyrolean.h"
#include "gyrolean_offset.h"
#include "gyrolean_story.h"

#include <algorithm>

extern bool g_iAlive;
extern "C" int CL_IsThirdPerson();

#define PI 3.14159265f
#define RAD(d) ((d) * (PI / 180.0f))
#define DEG(r) ((r) * (180.0f / PI))

static cvar_t *glean_enabled, *glean_fullscale, *glean_viewroll, *glean_ocr, *glean_ocr_soft, *glean_ocr_aimfix;
static cvar_t *glean_filter_min, *glean_filter_beta, *glean_gun_weight, *glean_gun_bounce, *glean_gun_heft;
static cvar_t *glean_neck, *glean_neck_reach_h, *glean_neck_reach_v, *glean_neck_curve, *glean_neck_speed, *glean_neck_settle;
static cvar_t *glean_neck_steady, *glean_neck_resp, *glean_neck_hold, *glean_neck_hold_settle, *glean_neck_lowpass, *glean_neck_deadzone;
static cvar_t *glean_debug, *glean_stick_curve;

static struct
{
	// lean, degrees, + = right
	float lean, leanPrev, leanSpeed, gun, gunVel;
	Vector offset;
	// neck, degrees, + = right / up
	float fY, fP, sVy, sVp, nY, nP, hVy, hVp;
	float gX, gY, aX, aY, lpX[4], lpY[4];
	bool lpReady, wait;	// wait: until the stick is back after the weapon wheel
	float rest;
	// crosshair, as the game last asked for it
	HSPRITE cross;
	Rect rcCross;
	int r, g, b;
	bool moved;
} gl;

static float Between(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static bool s_bWalk = false;
static void Walk_f()
{
	s_bWalk = !s_bWalk;
	gEngfuncs.pfnClientCmd(s_bWalk ? "+speed\n" : "-speed\n");
}

static void Stories_f()
{
	if (!GyroStory_Available())
	{
		gEngfuncs.Con_Printf("Gyro Lean: the story picker needs Gyro Lean for Half-Life 2.\n");
		return;
	}
	// In the middle of a game: keep a save, so nothing is lost by switching.
	const char* map = gEngfuncs.pfnGetLevelName();
	if (map && *map && g_iAlive && gEngfuncs.GetMaxClients() == 1)
		gEngfuncs.pfnClientCmd("save changestory\n");
	if (GyroStory_Open())
		gEngfuncs.pfnClientCmd("quit\n");
	else
		gEngfuncs.Con_Printf("Gyro Lean: couldn't start the story picker.\n");
}

void GyroLean_TakeSettings()
{
	GyroStory_TakeSettings([](const char* name, const char* value) { gEngfuncs.Cvar_Set((char*)name, (char*)value); });
}

void GyroLean_Init()
{
	const auto reg = [](const char* name, const char* value) { return gEngfuncs.pfnRegisterVariable((char*)name, (char*)value, FCVAR_ARCHIVE); };
	glean_enabled = reg("glean_enabled", "1");				// lean with the triggers
	glean_fullscale = reg("glean_fullscale", "45");			// degrees at a full trigger (matches the firmware)
	glean_viewroll = reg("glean_viewroll", "1");			// camera roll per degree of lean
	glean_ocr = reg("glean_ocr", "10");						// eye counter-roll zone, degrees
	glean_ocr_soft = reg("glean_ocr_soft", "4");
	glean_ocr_aimfix = reg("glean_ocr_aimfix", "1");
	glean_filter_min = reg("glean_filter_min", "1.5");
	glean_filter_beta = reg("glean_filter_beta", "0.15");
	glean_gun_weight = reg("glean_gun_weight", "7");
	glean_gun_bounce = reg("glean_gun_bounce", "0.65");
	glean_gun_heft = reg("glean_gun_heft", "1");
	glean_neck = reg("glean_neck", "1");					// right stick = neck (0 = normal stick look)
	glean_neck_reach_h = reg("glean_neck_reach_h", "90");
	glean_neck_reach_v = reg("glean_neck_reach_v", "20");
	glean_neck_curve = reg("glean_neck_curve", "2");
	glean_neck_speed = reg("glean_neck_speed", "520");
	glean_neck_settle = reg("glean_neck_settle", "0.22");
	glean_neck_steady = reg("glean_neck_steady", "0.2");
	glean_neck_resp = reg("glean_neck_resp", "0.2");
	glean_neck_hold = reg("glean_neck_hold", "0.04");
	glean_neck_hold_settle = reg("glean_neck_hold_settle", "0.5");
	glean_neck_lowpass = reg("glean_neck_lowpass", "4");
	glean_neck_deadzone = reg("glean_neck_deadzone", "0.12");
	glean_stick_curve = reg("glean_stick_curve", "1");		// left stick: 0 = linear, 1 = finer at small tilts
	glean_debug = gEngfuncs.pfnRegisterVariable("glean_debug", "0", 0);
	GyroWheel_Init();
	gEngfuncs.pfnAddCommand("glean_stories", Stories_f);	// "Change story" in the menu
	gEngfuncs.pfnAddCommand("glean_walk", Walk_f);			// walk / run toggle
	GyroLean_TakeSettings();
}

//============================================================================
// lean
//============================================================================
static float CameraLean(float lean)
{
	const float z = glean_ocr->value;
	if (z <= 0.0f)
		return lean;
	const float x = fabs(lean), w = std::min(glean_ocr_soft->value, 2.0f * z);
	float out;
	if (w <= 0.0f)
		out = std::max(0.0f, x - z);
	else if (x <= z - 0.5f * w)
		out = 0.0f;
	else if (x >= z + 0.5f * w)
		out = x - z;
	else
		out = (x - z + 0.5f * w) * (x - z + 0.5f * w) / (2.0f * w);
	return lean < 0.0f ? -out : out;
}

float GyroLean_CameraRoll() { return CameraLean(gl.lean) * glean_viewroll->value; }
float GyroLean_CounterRoll() { return (gl.lean - GyroLean_CameraRoll()) * glean_ocr_aimfix->value; }
float GyroLean_GunRoll() { return gl.gun; }
float GyroLean_CommandLean() { return gl.lean; }
void GyroLean_GetOffset(float* offset) { VectorCopy(gl.offset, offset); }

// How quickly each gun follows the lean: lower = heavier.
static float Heft()
{
	static const struct { const char* model; float mul; } s_heft[] =
	{
		{"grenade", 1.4f}, {"satchel", 1.3f}, {"tripmine", 1.3f}, {"squeak", 1.4f}, {"knife", 1.3f},
		{"9mmhandgun", 1.3f}, {"desert_eagle", 1.1f}, {"crowbar", 1.15f}, {"357", 1.0f}, {"9mmar", 1.0f},
		{"shotgun", 0.85f}, {"m40a1", 0.8f}, {"pipe_wrench", 0.8f}, {"bgrap", 0.9f}, {"hgun", 0.9f},
		{"crossbow", 0.75f}, {"saw", 0.65f}, {"gauss", 0.65f}, {"egon", 0.65f}, {"displacer", 0.6f},
		{"spore", 0.75f}, {"shock", 0.9f}, {"rpg", 0.6f},
	};
	cl_entity_t* view = gEngfuncs.GetViewModel();
	if (0 == glean_gun_heft->value || !view || !view->model)
		return 1.0f;
	for (const auto& h : s_heft)
	{
		if (strstr(view->model->name, h.model))
			return h.mul;
	}
	return 1.0f;
}

static void UpdateLean(float dt, float target)
{
	// adaptive smoothing: steady when nearly still, no lag on quick leans
	const float speed = (target - gl.leanPrev) / dt;
	gl.leanSpeed += (speed - gl.leanSpeed) * (dt / (dt + 1.0f / (2.0f * PI)));
	const float cutoff = std::max(0.1f, glean_filter_min->value + glean_filter_beta->value * (float)fabs(gl.leanSpeed));
	gl.leanPrev += (target - gl.leanPrev) * (dt / (dt + 1.0f / (2.0f * PI * cutoff)));
	gl.lean = fabs(gl.leanPrev) < 0.01f && target == 0.0f ? 0.0f : gl.leanPrev;

	// the gun's own weight: a damped spring towards the full lean
	const float gun = gl.lean * glean_viewroll->value, hz = glean_gun_weight->value * Heft();
	if (hz <= 0.0f || dt > 0.1f)
	{
		gl.gun = gun;
		gl.gunVel = 0.0f;
		return;
	}
	const float w = 2.0f * PI * hz, z = glean_gun_bounce->value;
	const int steps = (int)ceil(dt / 0.002f);
	for (int i = 0; i < steps; i++)
	{
		gl.gunVel += (w * w * (gun - gl.gun) - 2.0f * z * w * gl.gunVel) * (dt / steps);
		gl.gun += gl.gunVel * (dt / steps);
	}
}

static float ClientClear(const Vector& a, const Vector& b)
{
	pmtrace_t* tr = gEngfuncs.PM_TraceLine((float*)&a, (float*)&b, PM_TRACELINE_PHYSENTSONLY, 2, -1);
	if (!tr || 0 != tr->startsolid)
		return 1.0f;
	if (tr->ent > 0)	// characters don't stop a lean, only walls, doors and so on
	{
		physent_t* pe = gEngfuncs.pEventAPI->EV_GetPhysent(tr->ent);
		if (pe && pe->solid != SOLID_BSP)
			return 1.0f;
	}
	return tr->fraction;
}

//============================================================================
// neck
//============================================================================
static float LowPass(float* s, float x, float b0, float b1, float b2, float a1, float a2)
{
	const float y = b0 * x + b1 * s[0] + b2 * s[1] - a1 * s[2] - a2 * s[3];
	s[1] = s[0]; s[0] = x; s[3] = s[2]; s[2] = y;
	return y;
}

static void ResetNeck()
{
	gl.fY = gl.fP = gl.sVy = gl.sVp = gl.nY = gl.nP = gl.hVy = gl.hVp = gl.gX = gl.gY = gl.aX = gl.aY = 0.0f;
	gl.lpReady = false;
}

static void UpdateNeck(float dt, float x, float y, bool wheel)
{
	const float raw = sqrt(x * x + y * y);

	// The wheel borrows the stick. Afterwards the neck waits until the stick has rested in
	// the middle for a moment, so its spring back (and bounce) can't turn the head.
	if (wheel)
	{
		gl.wait = true;
		gl.rest = 0.0f;
	}
	else if (gl.wait)
	{
		gl.rest = raw < std::min(0.15f, glean_neck_deadzone->value) ? gl.rest + dt : 0.0f;
		gl.wait = gl.rest < 0.12f;
	}
	if (gl.wait)
	{
		gl.lpReady = false;
		gl.gX = gl.aX = x; gl.gY = gl.aY = y;
	}

	// steady the stick
	if (glean_neck_lowpass->value > 0.0f)
	{
		if (!gl.lpReady)
		{
			for (int i = 0; i < 4; i++) { gl.lpX[i] = x; gl.lpY[i] = y; }
			gl.lpReady = true;
		}
		const float hz = std::min(glean_neck_lowpass->value, 0.4f / dt);
		const float w = tan(PI * hz * dt), k = w * w, q = sqrt(2.0f), n = 1.0f / (1.0f + q * w + k);
		x = LowPass(gl.lpX, x, k * n, 2 * k * n, k * n, 2 * (k - 1) * n, (1 - q * w + k) * n);
		y = LowPass(gl.lpY, y, k * n, 2 * k * n, k * n, 2 * (k - 1) * n, (1 - q * w + k) * n);
	}
	const float R = glean_neck_hold->value;
	if (R > 0.0f)
	{
		const float ka = 1.0f - exp(-dt / 0.25f);
		gl.aX += (x - gl.aX) * ka; gl.aY += (y - gl.aY) * ka;
		const float dx = x - gl.gX, dy = y - gl.gY, d = sqrt(dx * dx + dy * dy);
		if (d > R)
		{
			gl.gX += dx * (d - R) / d; gl.gY += dy * (d - R) / d;
			gl.aX = gl.gX; gl.aY = gl.gY;
		}
		else
		{
			const float kc = 1.0f - exp(-dt / std::max(0.05f, glean_neck_hold_settle->value));
			gl.gX += (gl.aX - gl.gX) * kc; gl.gY += (gl.aY - gl.gY) * kc;
		}
		x = gl.gX; y = gl.gY;
	}
	float m = sqrt(x * x + y * y);
	if (raw >= 0.95f && m > 0.001f && m < raw)	// at the rim: reach all the way out
	{
		x *= raw / m; y *= raw / m; m = raw;
	}
	float tY = 0.0f, tP = 0.0f;
	const float dz = Between(glean_neck_deadzone->value, 0.0f, 0.9f);
	if (m > dz && !gl.wait)
	{
		const float r = pow(std::min(1.0f, (m - dz) / (1.0f - dz)), std::max(1.0f, glean_neck_curve->value)) / m;
		tY = x * r * glean_neck_reach_h->value;
		tP = y * r * glean_neck_reach_v->value;
	}

	// where the stick asks to look, then a head that turns there
	const float ad = 1.0f / (1.0f + 1.0f / (2.0f * PI * dt));
	gl.sVy += ((tY - gl.fY) / dt - gl.sVy) * ad;
	gl.sVp += ((tP - gl.fP) / dt - gl.sVp) * ad;
	const float cut = std::max(0.05f, glean_neck_steady->value + glean_neck_resp->value * (float)sqrt(gl.sVy * gl.sVy + gl.sVp * gl.sVp));
	const float k = 1.0f / (1.0f + 1.0f / (2.0f * PI * cut * dt));
	gl.fY += (tY - gl.fY) * k; gl.fP += (tP - gl.fP) * k;
	const float w = 4.0f / std::max(0.02f, glean_neck_settle->value), h = std::min(dt, 0.02f);
	gl.hVy += (w * w * (gl.fY - gl.nY) - 2.0f * w * gl.hVy) * h;
	gl.hVp += (w * w * (gl.fP - gl.nP) - 2.0f * w * gl.hVp) * h;
	const float hv = sqrt(gl.hVy * gl.hVy + gl.hVp * gl.hVp), top = glean_neck_speed->value;
	if (hv > top) { gl.hVy *= top / hv; gl.hVp *= top / hv; }
	gl.nY += gl.hVy * h; gl.nP += gl.hVp * h;
}

float GyroLean_StickCurve(float x) { return x * pow(fabs(x), std::max(0.0f, glean_stick_curve->value)); }
bool GyroNeck_Enabled() { return glean_neck && 0 != glean_neck->value; }
void GyroNeck_Get(float& pitch, float& yaw) { pitch = -gl.nP; yaw = -gl.nY; }
static bool NeckTurned() { return fabs(gl.nY) > 0.3f || fabs(gl.nP) > 0.3f; }

//============================================================================
// once per frame, from the view setup
//============================================================================
void GyroLean_Frame(ref_params_s* pparams)
{
	const float dt = pparams->frametime;
	if (dt <= 0.0f)
		return;

	const bool can = g_iAlive && pparams->health > 0 && 0 == CL_IsThirdPerson() && pparams->viewentity <= pparams->maxclients;
	GyroPad in = {};
	const bool pad = GyroLean_ReadPad(in);

	float target = 0.0f;
	if (can && pad && 0 != glean_enabled->value)
		target = Between((in.rt - in.lt) * glean_fullscale->value, -GLEAN_MAX, GLEAN_MAX);
	UpdateLean(dt, target);

	const bool wheel = GyroWheel_Frame(can && pad, in.rx, in.ry);
	if (can && pad && GyroNeck_Enabled())
		UpdateNeck(dt, in.rx, in.ry, wheel);
	else
		ResetNeck();

	gl.offset = Vector(0, 0, 0);
	if (can)
	{
		const Vector eye(pparams->simorg[0], pparams->simorg[1], pparams->simorg[2] + pparams->viewheight[2]);
		gl.offset = GyroLean_EyeOffset(eye, pparams->cl_viewangles[1], gl.lean, ClientClear);
	}

#ifndef _WIN32
	// Test builds only: console commands from a file.
	if (const char* path = getenv("GLEAN_TESTCMD"))
	{
		if (FILE* fp = fopen(path, "r"))
		{
			char line[256];
			while (fgets(line, sizeof(line), fp))
				gEngfuncs.pfnClientCmd(line);
			fclose(fp);
			remove(path);
		}
	}
#endif
	if (0 != glean_debug->value)
		gEngfuncs.Con_NPrintf(1, "lean %+.1f  roll %+.1f  gun %+.1f  peek %.1f  neck %+.1f %+.1f  pad %d", gl.lean, GyroLean_CameraRoll(), gl.gun, gl.offset.Length(), gl.nY, gl.nP, pad ? in.source : 0);
}

//============================================================================
// Crosshair: the engine always draws it in the middle of the screen. While the neck
// is turned the gun still points at your aim, so draw it there instead.
//============================================================================
void GyroLean_SetCrosshair(int hspr, Rect rc, int r, int g, int b)
{
	gl.cross = hspr;
	gl.rcCross = rc;
	gl.r = r; gl.g = g; gl.b = b;
	if (!gl.moved)
		gEngfuncs.pfnSetCrosshair(hspr, rc, r, g, b);
}

void GyroLean_DrawCrosshair()
{
	const bool move = NeckTurned() && gl.cross != 0;
	if (move != gl.moved)
	{
		gl.moved = move;
		Rect none = {0, 0, 0, 0};
		if (move)
			gEngfuncs.pfnSetCrosshair(0, none, 0, 0, 0);
		else
			gEngfuncs.pfnSetCrosshair(gl.cross, gl.rcCross, gl.r, gl.g, gl.b);
	}
	if (!move || 0 == CVAR_GET_FLOAT("crosshair"))
		return;

	extern Vector v_origin;
	Vector angles, forward, screen;
	gEngfuncs.GetViewAngles((float*)angles);
	Vector right, up;
	AngleVectors(angles, forward, right, up);
	const Vector point = v_origin + forward * 4096.0f;
	if (0 != gEngfuncs.pTriAPI->WorldToScreen((float*)&point, (float*)&screen))
		return;	// behind you
	const int w = gl.rcCross.right - gl.rcCross.left, h = gl.rcCross.bottom - gl.rcCross.top;
	if (w <= 0 || h <= 0)
		return;	// this weapon has none
	const int x = Between(XPROJECT(screen[0]), w / 2, ScreenWidth - w / 2), y = Between(YPROJECT(screen[1]), h / 2, ScreenHeight - h / 2);
	SPR_Set(gl.cross, gl.r, gl.g, gl.b);
	SPR_DrawHoles(0, x - w / 2, y - h / 2, &gl.rcCross);
}
