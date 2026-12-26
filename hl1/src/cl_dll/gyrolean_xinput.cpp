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
#include <setupapi.h>
#pragma comment(lib, "setupapi.lib")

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

// Steam gives a mod its own, empty, controller layout and answers XInput itself, so the
// controller can look unplugged. Then ask its driver directly, as XInput does underneath.
#pragma pack(push, 1)
struct DriverState
{
	WORD version;
	BYTE connected, unknown1, inputId;
	DWORD packet;
	BYTE unknown2, unknown3;
	WORD buttons;
	BYTE lt, rt;
	SHORT lx, ly, rx, ry;
	DWORD unknown4;
	WORD unknown5;
};
#pragma pack(pop)
static_assert(sizeof(DriverState) == 29, "layout is the driver's");

HANDLE s_driver = INVALID_HANDLE_VALUE;
BYTE s_driverSlot = 0;

bool AskDriver(HANDLE h, BYTE slot, PadState& st)
{
	const BYTE ask[3] = {0x01, 0x01, slot};	// version 1.1, which controller
	DriverState d = {};
	DWORD got = 0;
	if (!DeviceIoControl(h, 0x8000E00C, (void*)ask, sizeof(ask), &d, sizeof(d), &got, NULL) || got < 23 || d.connected != 1)
		return false;
	st.packet = d.packet;
	st.buttons = d.buttons;
	st.lt = d.lt; st.rt = d.rt;
	st.lx = d.lx; st.ly = d.ly; st.rx = d.rx; st.ry = d.ry;
	return true;
}

bool ReadDriver(PadState& st)
{
	if (s_driver != INVALID_HANDLE_VALUE)
	{
		if (AskDriver(s_driver, s_driverSlot, st))
			return true;
		CloseHandle(s_driver);
		s_driver = INVALID_HANDLE_VALUE;
	}
	static DWORD s_next = 0;
	if (s_next != 0 && (int)(GetTickCount() - s_next) < 0)
		return false;
	s_next = GetTickCount() + 1000;

	static const GUID xusb = {0xEC87F1E3, 0xC13B, 0x4100, {0xB5, 0xF7, 0x8B, 0x84, 0xD5, 0x42, 0x60, 0xCB}};
	HDEVINFO list = SetupDiGetClassDevsA(&xusb, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
	if (list == INVALID_HANDLE_VALUE)
		return false;
	bool ok = false;
	SP_DEVICE_INTERFACE_DATA item = {sizeof(item)};
	for (DWORD i = 0; !ok && SetupDiEnumDeviceInterfaces(list, NULL, &xusb, i, &item); i++)
	{
		union
		{
			SP_DEVICE_INTERFACE_DETAIL_DATA_A detail;
			char room[1024];
		} u;
		u.detail.cbSize = sizeof(u.detail);
		if (!SetupDiGetDeviceInterfaceDetailA(list, &item, &u.detail, sizeof(u), NULL, NULL))
			continue;
		HANDLE h = CreateFileA(u.detail.DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
		if (h == INVALID_HANDLE_VALUE)
			continue;
		for (BYTE slot = 0; slot < 4 && !ok; slot++)
		{
			if (AskDriver(h, slot, st))
			{
				s_driver = h;
				s_driverSlot = slot;
				ok = true;
			}
		}
		if (!ok)
			CloseHandle(h);
	}
	SetupDiDestroyDeviceInfoList(list);
	return ok;
}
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
	PadState st = {};
	bool ok = s_getState && s_pad < 4 && s_getState(s_pad, &st) == ERROR_SUCCESS;
	// Asking for a controller that isn't there is slow, so only look around once a second.
	if (s_getState && !ok && (s_pad < 4 || (int)(GetTickCount() - s_nextSearch) >= 0))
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
	pad.source = ok ? 1 : 2;
	if (!ok && !ReadDriver(st))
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
