//========= Gyro Lean for Half-Life ==========================================//
//
// "Change story" in the menu goes to the story picker, which lives in Gyro Lean for
// Half-Life 2, and the settings both games share are taken over from whichever was
// played last. Windows only; built apart from the game's headers.
//
//============================================================================//
#include "gyrolean_story.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include "gyrolean_settings.h"

namespace
{
// ...\steamapps\common\Half-Life\hl.exe -> ...\steamapps
bool Folders(std::string& game, std::string& steamapps)
{
	char exe[MAX_PATH];
	const DWORD n = GetModuleFileNameA(NULL, exe, sizeof(exe));
	if (0 == n || n >= sizeof(exe))
		return false;
	std::string s = exe;
	for (int i = 0; i < 3; i++)
	{
		const size_t p = s.rfind('\\');
		if (p == std::string::npos)
			return false;
		s.erase(p);
		if (i == 0)
			game = s;
	}
	steamapps = s;
	return true;
}
}

bool GyroStory_Available()
{
	std::string game, apps;
	return Folders(game, apps) && GetFileAttributesA((apps + "\\sourcemods\\gyrolean_hl2\\bin\\gyrolean_switch.exe").c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool GyroStory_Open()
{
	std::string game, apps;
	if (!Folders(game, apps))
		return false;
	const std::string home = apps + "\\sourcemods\\gyrolean_hl2", tool = home + "\\bin\\gyrolean_switch.exe";

	// How Half-Life 2 was running when it started this game; otherwise how it normally does.
	std::string dir = apps + "\\common\\Source SDK Base 2013 Singleplayer", run, saved;
	run = "\"" + dir + "\\hl2.exe\" -game \"" + home + "\" -novid";
	if (GyroSettings::Read(home + "\\gyrolean_home.txt", saved))
	{
		const size_t e = saved.find('\n');
		if (e != std::string::npos && GetFileAttributesA(saved.substr(0, e).c_str()) != INVALID_FILE_ATTRIBUTES)
		{
			dir = saved.substr(0, e);
			run = saved.substr(e + 1);
		}
	}
	char pid[32];
	sprintf_s(pid, sizeof(pid), "%lu", GetCurrentProcessId());
	std::string cmd = "\"" + tool + "\" " + pid + " \"" + home + "\\gyrolean_home.vtf\" \"" + dir + "\" " + run;
	cmd.push_back('\0');

	SetEnvironmentVariableA("GLEAN_OTHER_ENGINE", "1");	// the tool clears what Steam told this game
	STARTUPINFOA si = {sizeof(si)};
	PROCESS_INFORMATION pi = {};
	const BOOL ok = CreateProcessA(tool.c_str(), &cmd[0], NULL, NULL, FALSE, 0, NULL, dir.c_str(), &si, &pi);
	SetEnvironmentVariableA("GLEAN_OTHER_ENGINE", NULL);
	if (!ok)
		return false;
	AllowSetForegroundWindow(pi.dwProcessId);
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	return true;
}

void GyroStory_TakeSettings(void (*set)(const char* name, const char* value))
{
	std::string game, apps, from, own;
	if (!Folders(game, apps))
		return;
	const std::string config = game + "\\gyrolean_hl1\\config.cfg";
	std::string newest;
	ULONGLONG when = GyroSettings::Saved(config);
	static const char* const others[] = {"gyrolean_hl2", "gyrolean_ep1", "gyrolean_ep2"};
	for (int i = 0; i < 3; i++)
	{
		const std::string path = apps + "\\sourcemods\\" + others[i] + "\\cfg\\config.cfg";
		const ULONGLONG t = GyroSettings::Saved(path);
		if (t > when)
		{
			when = t;
			newest = path;
		}
	}
	if (newest.empty() || !GyroSettings::Read(newest, from) || !GyroSettings::Read(config, own) || own.size() < 200)
		return;
	std::vector<std::pair<std::string, std::string>> changed;
	const std::string merged = GyroSettings::Share(from, own, &changed);
	if (merged != own)
		GyroSettings::Write(config, merged);
	for (size_t i = 0; i < changed.size(); i++)
		set(changed[i].first.c_str(), changed[i].second.c_str());
}
#else
bool GyroStory_Available() { return false; }
bool GyroStory_Open() { return false; }
void GyroStory_TakeSettings(void (*)(const char*, const char*)) {}
#endif
