//========= Gyro Lean for Half-Life 2 (Mapbase / Source SDK 2013) ============//
//
// Windows side of the story picker: starting another story, and keeping one set
// of settings for all of them. Built without the precompiled header so windows.h
// can't clash with Source headers; nothing from Source is included.
//
//=============================================================================//

#if defined( _WIN32 ) && !defined( _X360 )

#undef fopen	// the project settings block it in favour of the engine's file system, which isn't used here
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <map>
#include "../../../../hl1/src/cl_dll/gyrolean_settings.h"	// shared with Half-Life

namespace
{
	// Folders (next to each other) that share settings.
	const char *s_pszGames[] = { "gyrolean_hl2", "gyrolean_ep1", "gyrolean_ep2" };
	const int NUM_GAMES = sizeof( s_pszGames ) / sizeof( s_pszGames[0] );

	// Lines of config.cfg that belong to one game, not to the player.
	bool IsPerGame( const std::string &strKey )
	{
		return strKey == "sv_unlockedchapters" || strKey == "sv_skyname" || strKey == "commentary_firstrun";
	}

	bool ReadFile( const std::string &strPath, std::string &strOut )
	{
		FILE *fp = fopen( strPath.c_str(), "rb" );
		if ( !fp )
			return false;
		char buf[4096];
		size_t n;
		strOut.clear();
		while ( ( n = fread( buf, 1, sizeof( buf ), fp ) ) > 0 )
			strOut.append( buf, n );
		fclose( fp );
		return true;
	}

	// Half-Life isn't one of the folders above: it has its own engine, in steamapps\common.
	const char *HL1_MOD = "gyrolean_hl1";
	std::string HalfLifeDir( const std::string &strParent )
	{
		return strParent.substr( 0, strParent.rfind( '\\' ) ) + "\\common\\Half-Life";
	}

	// If Half-Life was played last, take the settings both share from there.
	bool SyncFromHalfLife( const std::string &strParent, const std::string &strSelf, ULONGLONG nNewestHere )
	{
		std::string strFrom, strOwn, strTheirs = HalfLifeDir( strParent ) + "\\" + HL1_MOD + "\\config.cfg";
		std::string strOurs = strParent + "\\" + strSelf + "\\cfg\\config.cfg";
		if ( GyroSettings::Saved( strTheirs ) <= nNewestHere || !GyroSettings::Read( strTheirs, strFrom ) || !GyroSettings::Read( strOurs, strOwn ) || strOwn.size() < 200 )
			return false;
		std::string strNew = GyroSettings::Share( strFrom, strOwn );
		return strNew != strOwn && GyroSettings::Write( strOurs, strNew );
	}

	bool WriteTime( const std::string &strPath, FILETIME *pTime )
	{
		WIN32_FILE_ATTRIBUTE_DATA data;
		if ( !GetFileAttributesExA( strPath.c_str(), GetFileExInfoStandard, &data ) )
			return false;
		*pTime = data.ftLastWriteTime;
		return true;
	}

	// Of the sibling games' copies of a file, the most recently saved one that is
	// newer than ours. Empty if ours is the newest.
	std::string NewestSibling( const std::string &strParent, const std::string &strSelf, const char *pszFile )
	{
		FILETIME best;
		std::string strBest;
		if ( !WriteTime( strParent + "\\" + strSelf + pszFile, &best ) )
			ZeroMemory( &best, sizeof( best ) );
		for ( int i = 0; i < NUM_GAMES; i++ )
		{
			if ( !_stricmp( s_pszGames[i], strSelf.c_str() ) )
				continue;
			std::string strPath = strParent + "\\" + s_pszGames[i] + pszFile;
			FILETIME t;
			if ( WriteTime( strPath, &t ) && CompareFileTime( &t, &best ) > 0 )
			{
				best = t;
				strBest = strPath;
			}
		}
		return strBest;
	}

	void SplitLines( const std::string &str, std::vector< std::string > &lines )
	{
		size_t i = 0;
		while ( i < str.size() )
		{
			size_t e = str.find( '\n', i );
			if ( e == std::string::npos )
				e = str.size();
			std::string strLine = str.substr( i, e - i );
			if ( !strLine.empty() && strLine[strLine.size() - 1] == '\r' )
				strLine.erase( strLine.size() - 1 );
			lines.push_back( strLine );
			i = e + 1;
		}
	}

	std::string FirstWord( const std::string &strLine )
	{
		return strLine.substr( 0, strLine.find( ' ' ) );
	}

	bool SplitGameDir( const char *pszGameDir, std::string &strParent, std::string &strSelf )
	{
		std::string str = pszGameDir;
		for ( size_t i = 0; i < str.size(); i++ )
			if ( str[i] == '/' ) str[i] = '\\';
		while ( !str.empty() && str[str.size() - 1] == '\\' )
			str.erase( str.size() - 1 );
		size_t n = str.rfind( '\\' );
		if ( n == std::string::npos )
			return false;
		strParent = str.substr( 0, n );
		strSelf = str.substr( n + 1 );
		for ( int i = 0; i < NUM_GAMES; i++ )
			if ( !_stricmp( s_pszGames[i], strSelf.c_str() ) )
				return true;
		return false;
	}
}

// The new game's config.cfg: the player's settings from strFrom, with this game's
// own lines (unlocked chapters and so on) kept from strOwn.
std::string GyroLean_MergeConfig( const std::string &strFrom, const std::string &strOwn )
{
	std::vector< std::string > from, own;
	SplitLines( strFrom, from );
	SplitLines( strOwn, own );
	std::map< std::string, std::string > ownLines;	// settings only; binds come as a set
	for ( size_t i = 0; i < own.size(); i++ )
	{
		std::string k = FirstWord( own[i] );
		if ( !k.empty() && k != "bind" && k != "unbindall" && k[0] != '+' && k[0] != '-' && k[0] != '/' )
			ownLines[k] = own[i];
	}
	std::string strOut;
	for ( size_t i = 0; i < from.size(); i++ )
	{
		std::string k = FirstWord( from[i] );
		if ( IsPerGame( k ) )
			continue;	// added from ours below
		ownLines.erase( k );
		strOut += from[i] + "\r\n";
	}
	// Our own lines, and settings only this game has.
	for ( std::map< std::string, std::string >::iterator it = ownLines.begin(); it != ownLines.end(); ++it )
		strOut += it->second + "\r\n";
	return strOut;
}

// Called once at startup, before the engine reads config.cfg: whichever story was
// played last has the latest settings, so take them over. Returns true if it did.
static bool GyroLean_SyncStories( const std::string &strParent, const std::string &strSelf );
bool GyroLean_SyncSettings( const char *pszGameDir )
{
	std::string strParent, strSelf;
	if ( !SplitGameDir( pszGameDir, strParent, strSelf ) )
		return false;
	ULONGLONG nNewest = 0;
	for ( int i = 0; i < NUM_GAMES; i++ )
	{
		ULONGLONG n = GyroSettings::Saved( strParent + "\\" + s_pszGames[i] + "\\cfg\\config.cfg" );
		if ( n > nNewest )
			nNewest = n;
	}
	bool bStories = GyroLean_SyncStories( strParent, strSelf );
	return SyncFromHalfLife( strParent, strSelf, nNewest ) || bStories;
}

static bool GyroLean_SyncStories( const std::string &strParent, const std::string &strSelf )
{
	static const char *whole[] = { "\\cfg\\360controller.cfg", "\\cfg\\glean_prompts.txt" };
	for ( int i = 0; i < 2; i++ )
	{
		std::string strNew = NewestSibling( strParent, strSelf, whole[i] );
		if ( !strNew.empty() )
			CopyFileA( strNew.c_str(), ( strParent + "\\" + strSelf + whole[i] ).c_str(), FALSE );	// keeps the time stamp
	}

	std::string strOwnPath = strParent + "\\" + strSelf + "\\cfg\\config.cfg", strFrom, strOwn;
	std::string strNew = NewestSibling( strParent, strSelf, "\\cfg\\config.cfg" );
	if ( strNew.empty() || !ReadFile( strNew, strFrom ) || strFrom.size() < 200 || strFrom.find( "unbindall" ) == std::string::npos )
		return false;	// nothing newer, or it looks broken
	ReadFile( strOwnPath, strOwn );
	std::string strOut = GyroLean_MergeConfig( strFrom, strOwn );

	// Write beside it and swap, so a crash can't leave half a file.
	std::string strTemp = strOwnPath + ".new";
	FILE *fp = fopen( strTemp.c_str(), "wb" );
	if ( !fp )
		return false;
	bool bOK = fwrite( strOut.data(), 1, strOut.size(), fp ) == strOut.size();
	bOK = ( fclose( fp ) == 0 ) && bOK;
	if ( !bOK || !MoveFileExA( strTemp.c_str(), strOwnPath.c_str(), MOVEFILE_REPLACE_EXISTING ) )
	{
		DeleteFileA( strTemp.c_str() );
		return false;
	}
	return true;
}

// This game's command line, pointed at another game folder.
std::string GyroLean_NewCommandLine( const char *pszOld, const char *pszExe, const char *pszGameDir )
{
	// Split into words, keeping quotes as they are; the first one is the program itself.
	std::vector< std::string > words;
	for ( const char *p = pszOld; *p; )
	{
		while ( *p == ' ' ) p++;
		const char *pStart = p;
		bool bQuoted = false;
		for ( ; *p && ( bQuoted || *p != ' ' ); p++ )
			if ( *p == '"' ) bQuoted = !bQuoted;
		if ( p > pStart )
			words.push_back( std::string( pStart, p - pStart ) );
	}
	std::string strOut = std::string( "\"" ) + pszExe + "\"";
	for ( size_t i = 1; i < words.size(); i++ )
	{
		const char *w = words[i].c_str();
		bool bValue = i + 1 < words.size() && words[i + 1][0] != '-' && words[i + 1][0] != '+';
		if ( !_stricmp( w, "-game" ) || !_stricmp( w, "+map" ) || !_stricmp( w, "+load" ) )
		{
			if ( bValue ) i++;
			continue;
		}
		if ( !_stricmp( w, "-gleanstory" ) || !_stricmp( w, "-novid" ) )
			continue;
		strOut += " " + words[i];
	}
	// -gleanstory: already chosen, don't show the picker again. -novid: skip the Valve intro.
	return strOut + " -game \"" + pszGameDir + "\" -gleanstory -novid";
}

// Starts the program that waits for this game to close and opens the other one.
// The caller quits the game when this returns true.
bool GyroLean_StartStory( const char *pszThisGameDir, const char *pszFolder, const char *pszPicture )
{
	std::string strParent, strSelf;
	if ( !SplitGameDir( pszThisGameDir, strParent, strSelf ) )
		return false;
	std::string strSwitch = strParent + "\\" + strSelf + "\\bin\\gyrolean_switch.exe";
	char szExe[MAX_PATH];
	DWORD n = GetModuleFileNameA( NULL, szExe, sizeof( szExe ) );
	if ( !n || n >= sizeof( szExe ) )
		return false;
	std::string strDir = szExe;
	strDir.erase( strDir.rfind( '\\' ) );

	std::string strNew = GyroLean_NewCommandLine( GetCommandLineA(), szExe, ( strParent + "\\" + pszFolder ).c_str() );
	bool bHalfLife = !_stricmp( pszFolder, HL1_MOD );
	if ( bHalfLife )
	{
		// Leave a note of how to come back: Half-Life 2 with these options and the picker open.
		std::string strHome = GyroLean_NewCommandLine( GetCommandLineA(), szExe, ( strParent + "\\gyrolean_hl2" ).c_str() );
		size_t n = strHome.find( " -gleanstory" );
		if ( n != std::string::npos )
			strHome.erase( n, 12 );
		GyroSettings::Write( strParent + "\\gyrolean_hl2\\gyrolean_home.txt", strDir + "\n" + strHome );
		strDir = HalfLifeDir( strParent );
		strNew = "\"" + strDir + "\\hl.exe\" -game " + HL1_MOD + " -novid";
		SetEnvironmentVariableA( "GLEAN_OTHER_ENGINE", "1" );	// the tool clears what Steam told this game
	}
	char szPid[32];
	sprintf_s( szPid, sizeof( szPid ), "%lu", GetCurrentProcessId() );
	std::string strCmd = "\"" + strSwitch + "\" " + szPid + " \"" + pszPicture + "\" \"" + strDir + "\" " + strNew;

	STARTUPINFOA si;
	PROCESS_INFORMATION pi;
	ZeroMemory( &si, sizeof( si ) );
	si.cb = sizeof( si );
	std::vector< char > cmd( strCmd.begin(), strCmd.end() );
	cmd.push_back( 0 );
	BOOL bStarted = CreateProcessA( strSwitch.c_str(), &cmd[0], NULL, NULL, FALSE, 0, NULL, strDir.c_str(), &si, &pi );
	SetEnvironmentVariableA( "GLEAN_OTHER_ENGINE", NULL );
	if ( !bStarted )
		return false;
	AllowSetForegroundWindow( pi.dwProcessId );
	CloseHandle( pi.hThread );
	CloseHandle( pi.hProcess );
	return true;
}

// Is a sibling story installed?
bool GyroLean_HasStory( const char *pszThisGameDir, const char *pszFolder )
{
	std::string strParent, strSelf;
	if ( !SplitGameDir( pszThisGameDir, strParent, strSelf ) )
		return false;
	if ( !_stricmp( pszFolder, HL1_MOD ) )
	{
		std::string strDir = HalfLifeDir( strParent );
		return GetFileAttributesA( ( strDir + "\\hl.exe" ).c_str() ) != INVALID_FILE_ATTRIBUTES
			&& GetFileAttributesA( ( strDir + "\\" + HL1_MOD + "\\liblist.gam" ).c_str() ) != INVALID_FILE_ATTRIBUTES;
	}
	return GetFileAttributesA( ( strParent + "\\" + pszFolder + "\\gameinfo.txt" ).c_str() ) != INVALID_FILE_ATTRIBUTES;
}

#else

bool GyroLean_SyncSettings( const char * ) { return false; }
bool GyroLean_StartStory( const char *, const char *, const char * ) { return false; }
bool GyroLean_HasStory( const char *, const char * ) { return false; }

#endif
