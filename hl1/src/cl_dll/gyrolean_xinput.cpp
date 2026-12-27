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


//============================================================================
// Menus. Half-Life's menus only know the keyboard and mouse; normally Steam's own
// controller layout presses these same keys for them.
//============================================================================
static unsigned int s_menuButtons = 0;	// pressed in a menu: the game ignores them until let go

static bool MenuOpen()
{
	DWORD pid = 0;
	GetWindowThreadProcessId(GetForegroundWindow(), &pid);
	CURSORINFO ci = {sizeof(ci)};
	return pid == GetCurrentProcessId() && GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING) != 0;
}

static void Key(WORD vk, bool down)
{
	INPUT in = {};
	in.type = INPUT_KEYBOARD;
	in.ki.wVk = vk;
	in.ki.wScan = (WORD)MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
	in.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (vk >= VK_LEFT && vk <= VK_DOWN ? KEYEVENTF_EXTENDEDKEY : 0);
	SendInput(1, &in, sizeof(in));
}

void GyroMenu_Frame()
{
	// The same keys as Steam's layout for Half-Life: B is Ctrl+F4, "close window".
	static const struct { WORD key, with; bool repeats; } keys[] = {
		{VK_UP, 0, true}, {VK_DOWN, 0, true}, {VK_LEFT, 0, true}, {VK_RIGHT, 0, true},
		{VK_RETURN, 0, false}, {VK_F4, VK_CONTROL, false}, {VK_SPACE, 0, false}};
	static unsigned int s_down = 0;
	static DWORD s_repeat = 0;

	GyroPad pad = {};
	unsigned int want = 0;
	if (MenuOpen() && GyroLean_ReadPad(pad))
	{
		s_menuButtons |= pad.buttons;
		const float push = 0.6f;
		const bool sideways = pad.lx * pad.lx > pad.ly * pad.ly;
		if ((pad.buttons & (1 << 11)) != 0 || (!sideways && pad.ly > push)) want |= 1 << 0;
		if ((pad.buttons & (1 << 12)) != 0 || (!sideways && pad.ly < -push)) want |= 1 << 1;
		if ((pad.buttons & (1 << 13)) != 0 || (sideways && pad.lx < -push)) want |= 1 << 2;
		if ((pad.buttons & (1 << 14)) != 0 || (sideways && pad.lx > push)) want |= 1 << 3;
		if ((pad.buttons & (1 << 0)) != 0) want |= 1 << 4;	// A
		if ((pad.buttons & (1 << 1)) != 0) want |= 1 << 5;	// B
		if ((pad.buttons & (1 << 2)) != 0) want |= 1 << 6;	// X
	}
	// Already held when the menu came up: not meant for it.
	static bool s_wasOpen = false;
	static unsigned int s_ignore = 0;
	const bool open = MenuOpen();
	if (open && !s_wasOpen)
		s_ignore = want;
	s_wasOpen = open;
	s_ignore &= want;
	want &= ~s_ignore;

	if (want == 0 && s_down == 0)
		return;
	const DWORD now = GetTickCount();
	const bool again = (int)(now - s_repeat) >= 0;
	for (int i = 0; i < 7; i++)
	{
		const bool is = (want & (1 << i)) != 0, was = (s_down & (1 << i)) != 0;
		if (is && (!was || (keys[i].repeats && again)))
		{
			if (!was && keys[i].with)
				Key(keys[i].with, true);
			Key(keys[i].key, true);
			s_repeat = now + (was ? 90 : 400);
		}
		else if (!is && was)
		{
			Key(keys[i].key, false);
			if (keys[i].with)
				Key(keys[i].with, false);
		}
	}
	s_down = want;
}

unsigned int GyroMenu_ForGame(unsigned int buttons)
{
	if (MenuOpen())
	{
		s_menuButtons |= buttons;
		return 0;
	}
	s_menuButtons &= buttons;
	return buttons & ~s_menuButtons;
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
void GyroMenu_Frame() {}
unsigned int GyroMenu_ForGame(unsigned int buttons) { return buttons; }
#endif
