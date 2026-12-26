//========= Gyro Lean for Half-Life ==========================================//
//
// The triggers and the right stick, straight from Windows, so each trigger is read
// on its own. Built apart from the game's headers, which clash with windows.h.
//
//============================================================================//
#include "gyrolean.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace
{
struct PadState
{
	DWORD packet;
	WORD buttons;
	BYTE lt, rt;
	SHORT lx, ly, rx, ry;
};
typedef DWORD(WINAPI* GetStateFn)(DWORD, PadState*);
}

bool GyroLean_ReadPad(GyroPad& pad)
{
	static GetStateFn s_getState = NULL;
	static bool s_tried = false;
	static DWORD s_pad = 0, s_nextSearch = 0;
	if (!s_tried)
	{
		s_tried = true;
		const char* dlls[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"};
		for (int i = 0; i < 3 && !s_getState; i++)
		{
			if (HMODULE h = LoadLibraryA(dlls[i]))
				s_getState = (GetStateFn)GetProcAddress(h, "XInputGetState");
		}
	}
	if (!s_getState)
		return false;
	PadState st = {};
	bool ok = s_pad < 4 && s_getState(s_pad, &st) == ERROR_SUCCESS;
	// Asking for a controller that isn't there is slow, so only look around once a second.
	if (!ok && (s_pad < 4 || (int)(GetTickCount() - s_nextSearch) >= 0))
	{
		s_pad = 4;
		s_nextSearch = GetTickCount() + 1000;
		for (DWORD i = 0; i < 4 && !ok; i++)
		{
			if (s_getState(i, &st) == ERROR_SUCCESS)
			{
				s_pad = i;
				ok = true;
			}
		}
	}
	if (!ok)
		return false;
	pad.lt = st.lt / 255.0f;
	pad.rt = st.rt / 255.0f;
	pad.lx = st.lx / 32767.0f;
	pad.ly = st.ly / 32767.0f;
	pad.rx = st.rx / 32767.0f;
	pad.ry = st.ry / 32767.0f;
	// A B X Y, back, guide, start, stick clicks, shoulders, D-pad up down left right
	static const WORD order[] = {0x1000, 0x2000, 0x4000, 0x8000, 0x20, 0x400, 0x10, 0x40, 0x80, 0x100, 0x200, 1, 2, 4, 8};
	pad.buttons = 0;
	for (int i = 0; i < 15; i++)
		pad.buttons |= (st.buttons & order[i]) != 0 ? 1u << i : 0u;
	return true;
}

#else
#include <cstdio>
#include <cstdlib>
// Test builds only: "lt rt rx ry [lx ly buttons]" from a file.
bool GyroLean_ReadPad(GyroPad& pad)
{
	static const char* path = getenv("GLEAN_TESTPAD");
	FILE* fp = path ? fopen(path, "r") : NULL;
	if (!fp)
		return false;
	pad = GyroPad();
	const bool ok = fscanf(fp, "%f %f %f %f %f %f %u", &pad.lt, &pad.rt, &pad.rx, &pad.ry, &pad.lx, &pad.ly, &pad.buttons) >= 4;
	fclose(fp);
	return ok;
}
#endif
