//========= Gyro Lean for Half-Life ==========================================//
//
// Weapon wheels, as in Gyro Lean for Half-Life 2. Hold R2 (+glean_wheel) for the guns
// or L2 (+glean_wheel2) for explosives and experimental weapons, point with the right
// stick, and let go of either to take the weapon out.
//
// Without touching the stick: a tap of R2 swaps between the crowbar and the weapon you
// had before it, a tap of L2 takes out grenades. The icon in the middle of the wheel is
// always what a tap would bring out.
//
// Icons, numbers, colours and sounds are the game's own weapon menu's.
//
//============================================================================//
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "triangleapi.h"
#include "ammohistory.h"
#include "gyrolean.h"

#include <string.h>
#include <cmath>
#include <algorithm>

extern bool g_iAlive;
extern int g_weaponselect;

#define PI 3.14159265f

static cvar_t *glean_wheel, *glean_wheel_open, *glean_wheel_release, *glean_wheel_size;

static bool s_down[2];		// the wheel buttons
static bool s_open;			// a wheel is showing
static bool s_tapOnly;		// the wheel is empty, but a tap still works
static bool s_used;			// already picked during this press
static int s_set;			// 0 = guns (R2), 1 = explosives (L2)
static int s_list[MAX_WEAPONS], s_count;
static int s_pointed;		// weapon id, 0 = none
static int s_held;			// in hand
static int s_before[2];		// [0] = held before this one, [1] = last one that wasn't melee
static HSPRITE s_white;

static WEAPON* Weapon(int id)
{
	return id > 0 && id < MAX_WEAPONS && gHUD.HasWeapon(id) && 0 != gWR.GetWeapon(id)->iId ? gWR.GetWeapon(id) : NULL;
}

static bool OneOf(const WEAPON* p, const char* const* names)
{
	for (; *names; names++)
	{
		if (!strcmp(p->szName, *names))
			return true;
	}
	return false;
}

static bool IsCenter(const WEAPON* p, int set)
{
	static const char* const melee[] = {"weapon_crowbar", NULL};
	static const char* const grenades[] = {"weapon_handgrenade", NULL};
	return OneOf(p, set == 0 ? melee : grenades);
}

static bool IsExplosive(const WEAPON* p)
{
	static const char* const names[] = {"weapon_rpg", "weapon_gauss", "weapon_egon", "weapon_hornetgun",
		"weapon_satchel", "weapon_tripmine", "weapon_snark", NULL};
	return OneOf(p, names);
}

static WEAPON* FindCenter(int set)
{
	for (int i = 1; i < MAX_WEAPONS; i++)
	{
		if (WEAPON* p = Weapon(i); p && IsCenter(p, set))
			return p;
	}
	return NULL;
}

// What a tap brings out. The crowbar and the last other weapon swap places.
static WEAPON* TapWeapon(int set)
{
	WEAPON* center = FindCenter(set);
	if (set == 1)
		return center;
	if (center && center->iId != s_held)
		return center;
	WEAPON* last = Weapon(s_before[center ? 1 : 0]);
	if (last && last->iId != s_held && gWR.HasAmmo(last))
		return last;
	// It's used up (or this is a loaded game): the first gun that can shoot.
	for (int i = 0; i < s_count; i++)
	{
		WEAPON* p = Weapon(s_list[i]);
		if (p && p->iId != s_held && gWR.HasAmmo(p))
			return p;
	}
	return NULL;
}

void GyroWheel_Holding(int id)
{
	if (id == s_held)
		return;
	s_before[0] = s_held;
	s_held = id;
	WEAPON* p = Weapon(id);
	if (p && !IsCenter(p, 0))
		s_before[1] = id;
}

static void BuildList()
{
	s_count = 0;
	for (int i = 1; i < MAX_WEAPONS; i++)
	{
		WEAPON* p = Weapon(i);
		if (p && !IsCenter(p, 0) && !IsCenter(p, 1) && IsExplosive(p) == (s_set == 1))
			s_list[s_count++] = i;
	}
	// the same order as the weapon menu, clockwise from the top
	std::sort(s_list, s_list + s_count, [](int a, int b)
		{
			const WEAPON *p = gWR.GetWeapon(a), *q = gWR.GetWeapon(b);
			return p->iSlot * 100 + p->iSlotPos < q->iSlot * 100 + q->iSlotPos;
		});
}

static void Pick(WEAPON* p)
{
	if (!p || p->iId == s_held)
		return;
	if (!gWR.HasAmmo(p))
	{
		PlaySound("common/wpn_denyselect.wav", 1);
		return;
	}
	ServerCmd(p->szName);
	g_weaponselect = p->iId;
	PlaySound("common/wpn_select.wav", 1);
}

static void Close() { s_open = s_tapOnly = false; s_pointed = 0; }

bool GyroWheel_Frame(bool can, float x, float y)
{
	if (!can || 0 == glean_wheel->value || !gHUD.HasSuit())
	{
		Close();
		s_used = s_down[0] || s_down[1];	// a button still held doesn't open it later
		return false;
	}
	// The button that opened the wheel decides which one it is until it's let go.
	if (!s_open && !s_tapOnly && !s_used)
		s_set = !s_down[0] && s_down[1] ? 1 : 0;

	if (s_used ? !s_down[0] && !s_down[1] : !s_down[s_set])
	{
		if (s_open || s_tapOnly)
			Pick(0 != s_pointed ? Weapon(s_pointed) : TapWeapon(s_set));
		const bool pointed = 0 != s_pointed;
		Close();
		s_used = false;
		return pointed;
	}
	if (s_used)
		return false;

	const float push = sqrt(x * x + y * y);
	BuildList();
	if (s_count == 0)
	{
		s_open = false;
		s_tapOnly = push < glean_wheel_open->value;
		s_used = !s_tapOnly;
		return false;
	}
	s_tapOnly = false;
	s_open = true;
	if (push >= glean_wheel_open->value)
	{
		const float step = 2.0f * PI / s_count;
		float a = atan2(x, y) + step * 0.5f;
		if (a < 0.0f)
			a += 2.0f * PI;
		const int now = s_list[std::min((int)(a / step), s_count - 1)];
		if (now != s_pointed)
		{
			s_pointed = now;
			PlaySound("common/wpn_moveselect.wav", 1);
		}
	}
	else if (push < glean_wheel_release->value && 0 != s_pointed)
	{
		Pick(Weapon(s_pointed));
		Close();
		s_used = true;
	}
	return true;
}

//============================================================================
// drawing
//============================================================================
static void Corner(float u, float v, float x, float y)
{
	gEngfuncs.pTriAPI->TexCoord2f(u, v);
	gEngfuncs.pTriAPI->Vertex3f(x, y, 0);
}

static void DrawSlice(float cx, float cy, float a0, float a1, float inner, float outer, float r, float g, float b, float alpha)
{
	triangleapi_t* tri = gEngfuncs.pTriAPI;
	if (!tri->SpriteTexture((model_s*)gEngfuncs.GetSpritePointer(s_white), 0))
		return;
	tri->RenderMode(kRenderTransAlpha);
	tri->CullFace(TRI_NONE);
	tri->Color4f(r, g, b, alpha);
	tri->Begin(TRI_QUADS);
	const int n = std::max(2, (int)((a1 - a0) / 0.07f));
	for (int i = 0; i < n; i++)
	{
		const float p = a0 + (a1 - a0) * i / n, q = a0 + (a1 - a0) * (i + 1) / n;
		Corner(0.5f, 0.5f, cx + sin(p) * inner, cy - cos(p) * inner);
		Corner(0.5f, 0.5f, cx + sin(p) * outer, cy - cos(p) * outer);
		Corner(0.5f, 0.5f, cx + sin(q) * outer, cy - cos(q) * outer);
		Corner(0.5f, 0.5f, cx + sin(q) * inner, cy - cos(q) * inner);
	}
	tri->End();
	tri->RenderMode(kRenderNormal);
	tri->CullFace(TRI_FRONT);
}

static void DrawIcon(const WEAPON* p, float x, float y, float maxWide, bool bright)
{
	const HSPRITE spr = bright && 0 != p->hActive ? p->hActive : p->hInactive;
	const Rect& rc = bright && 0 != p->hActive ? p->rcActive : p->rcInactive;
	const float w = rc.right - rc.left, h = rc.bottom - rc.top;
	if (0 == spr || w <= 0 || h <= 0 || !gEngfuncs.pTriAPI->SpriteTexture((model_s*)gEngfuncs.GetSpritePointer(spr), 0))
		return;
	int r, g, b;
	UnpackRGB(r, g, b, gWR.HasAmmo(const_cast<WEAPON*>(p)) ? RGB_YELLOWISH : RGB_REDISH);
	const float s = maxWide / w, dx = w * s * 0.5f, dy = h * s * 0.5f, tw = SPR_Width(spr, 0), th = SPR_Height(spr, 0);
	const float u0 = (rc.left + 0.5f) / tw, u1 = (rc.right - 0.5f) / tw, v0 = (rc.top + 0.5f) / th, v1 = (rc.bottom - 0.5f) / th;
	triangleapi_t* tri = gEngfuncs.pTriAPI;
	tri->RenderMode(kRenderTransAdd);
	tri->CullFace(TRI_NONE);
	tri->Color4f(r / 255.0f, g / 255.0f, b / 255.0f, 1.0f);
	tri->Begin(TRI_QUADS);
	Corner(u0, v0, x - dx, y - dy);
	Corner(u1, v0, x + dx, y - dy);
	Corner(u1, v1, x + dx, y + dy);
	Corner(u0, v1, x - dx, y + dy);
	tri->End();
	tri->RenderMode(kRenderNormal);
	tri->CullFace(TRI_FRONT);
}

// The HUD's own digits, in the middle: "17 | 67", or just the reserve.
static void DrawAmmo(const WEAPON* p, int cx, int y)
{
	if (p->iAmmoType <= 0)
		return;
	int r, g, b;
	UnpackRGB(r, g, b, RGB_YELLOWISH);
	const int digit = gHUD.GetSpriteRect(gHUD.m_HUD_number_0).right - gHUD.GetSpriteRect(gHUD.m_HUD_number_0).left;
	const int gap = digit / 2, bar = std::max(1, digit / 10);
	const auto wide = [digit](int n) { return (n > 99 ? 3 : n > 9 ? 2 : 1) * digit; };
	const auto flags = [](int n) { return DHN_DRAWZERO | (n > 99 ? DHN_3DIGITS : n > 9 ? DHN_2DIGITS : 0); };
	const int reserve = gWR.CountAmmo(p->iAmmoType);
	if (p->iClip < 0)
	{
		gHUD.DrawHudNumber(cx - wide(reserve) / 2, y, flags(reserve), reserve, r, g, b);
		return;
	}
	int x = cx - (wide(p->iClip) + gap * 2 + bar + wide(reserve)) / 2;
	gHUD.DrawHudNumber(x, y, flags(p->iClip), p->iClip, r, g, b);
	x += wide(p->iClip) + gap;
	FillRGBA(x, y, bar, gHUD.m_iFontHeight, r, g, b, 100);
	gHUD.DrawHudNumber(x + bar + gap, y, flags(reserve), reserve, r, g, b);
}

void GyroWheel_Draw()
{
	if (!s_open || s_count <= 0)
		return;
	if (0 == s_white)
		s_white = SPR_Load("sprites/white.spr");

	const float cx = ScreenWidth * 0.5f, cy = ScreenHeight * 0.5f;
	const float outer = ScreenHeight * glean_wheel_size->value, inner = outer * 0.42f, mid = (inner + outer) * 0.5f;
	const float step = 2.0f * PI / s_count, gap = s_count > 1 ? 0.021f : 0.0f;
	for (int i = 0; i < s_count; i++)
	{
		WEAPON* p = Weapon(s_list[i]);
		if (!p)
			continue;
		const float a = i * step;
		const bool pointed = p->iId == s_pointed;
		DrawSlice(cx, cy, a - step * 0.5f + gap, a + step * 0.5f - gap, inner, pointed ? outer * 1.05f : outer, 0, 0, 0, p->iId == s_held ? 0.65f : 0.45f);
		if (pointed)
			DrawSlice(cx, cy, a - step * 0.5f + gap, a + step * 0.5f - gap, inner, outer * 1.05f, 1.0f, 0.63f, 0.0f, 0.28f);
		// as wide as fits: across the slice at the sides, along it at the top and bottom
		const float along = 2.0f * mid * sin(std::min(step, PI) * 0.5f) * 0.85f, across = (outer - inner) * 0.92f;
		const float side = fabs(sin(a));
		DrawIcon(p, cx + sin(a) * mid, cy - cos(a) * mid, std::min(outer * 0.62f, along + (across - along) * side), pointed);
	}
	WEAPON* tap = TapWeapon(s_set);
	if (tap)
		DrawIcon(tap, cx, cy - inner * 0.5f, inner * 1.1f, 0 == s_pointed);
	if (WEAPON* info = Weapon(0 != s_pointed ? s_pointed : s_held))
		DrawAmmo(info, (int)cx, (int)(cy + inner * 0.3f));
}

void GyroWheel_VidInit() { s_white = 0; Close(); }

static void Down0() { s_down[0] = true; }
static void Up0() { s_down[0] = false; }
static void Down1() { s_down[1] = true; }
static void Up1() { s_down[1] = false; }

void GyroWheel_Init()
{
	const auto reg = [](const char* name, const char* value) { return gEngfuncs.pfnRegisterVariable((char*)name, (char*)value, FCVAR_ARCHIVE); };
	glean_wheel = reg("glean_wheel", "1");
	glean_wheel_open = reg("glean_wheel_open", "0.5");			// push the stick this far to point (0-1)
	glean_wheel_release = reg("glean_wheel_release", "0.25");	// and back inside this to take the weapon
	glean_wheel_size = reg("glean_wheel_size", "0.34");			// radius, fraction of the screen height
	gEngfuncs.pfnAddCommand("+glean_wheel", Down0);
	gEngfuncs.pfnAddCommand("-glean_wheel", Up0);
	gEngfuncs.pfnAddCommand("+glean_wheel2", Down1);
	gEngfuncs.pfnAddCommand("-glean_wheel2", Up1);
}
