//========= Gyro Lean for Half-Life 2 ========================================//
//
// gyrolean_switch.exe - changes from one story to another.
//
// The engine can only load one game per run (and only one copy may run), so
// changing story means closing the game and starting it again with another
// -game folder. This little program bridges the gap: it covers the screen with
// the chosen story's picture, waits for the old game to finish, starts the new
// one, and goes away as soon as the new game's window is up.
//
//   gyrolean_switch.exe <old process id> <picture.vtf> <folder to run in> <command line...>
//
//============================================================================//

#ifndef WINVER
#define WINVER 0x0601
#define _WIN32_WINNT 0x0601
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static const DWORD OLD_GAME_WAIT = 20000;	// ms to let the old game close by itself
static const DWORD NEW_GAME_WAIT = 60000;	// ms to wait for the new game's window
static const DWORD HANDOVER = 1500;			// ms the picture stays behind the new window

static unsigned char *s_pPixels = NULL;		// 32-bit BGRX, top row first
static int s_nW = 0, s_nH = 0;

// Valve texture (VTF), DXT1 only: the full-size picture is the last thing in the file.
static bool LoadPicture( const wchar_t *pszFile )
{
	FILE *fp = _wfopen( pszFile, L"rb" );
	if ( !fp )
		return false;
	fseek( fp, 0, SEEK_END );
	long nLen = ftell( fp );
	fseek( fp, 0, SEEK_SET );
	unsigned char *pData = ( nLen > 64 && nLen < 64 * 1024 * 1024 ) ? (unsigned char *)malloc( nLen ) : NULL;
	bool bOK = pData && fread( pData, 1, nLen, fp ) == (size_t)nLen;
	fclose( fp );
	if ( bOK )
	{
		int w = pData[16] | ( pData[17] << 8 ), h = pData[18] | ( pData[19] << 8 );
		int nFormat = pData[52] | ( pData[53] << 8 ) | ( pData[54] << 16 ) | ( pData[55] << 24 );
		long nSize = (long)w * h / 2;
		bOK = !memcmp( pData, "VTF", 4 ) && nFormat == 13 && w >= 4 && h >= 4 && w <= 4096 && h <= 4096 && !( w & 3 ) && !( h & 3 ) && nSize <= nLen - 64;
		if ( bOK )
		{
			s_pPixels = (unsigned char *)malloc( (size_t)w * h * 4 );
			bOK = s_pPixels != NULL;
		}
		if ( bOK )
		{
			const unsigned char *p = pData + nLen - nSize;
			for ( int by = 0; by < h; by += 4 )
			{
				for ( int bx = 0; bx < w; bx += 4, p += 8 )
				{
					int c0 = p[0] | ( p[1] << 8 ), c1 = p[2] | ( p[3] << 8 );
					int c[4][3];	// b, g, r
					const int src[2] = { c0, c1 };
					for ( int i = 0; i < 2; i++ )
					{
						c[i][0] = ( src[i] & 31 ) * 255 / 31;
						c[i][1] = ( ( src[i] >> 5 ) & 63 ) * 255 / 63;
						c[i][2] = ( ( src[i] >> 11 ) & 31 ) * 255 / 31;
					}
					for ( int k = 0; k < 3; k++ )
					{
						c[2][k] = c0 > c1 ? ( 2 * c[0][k] + c[1][k] ) / 3 : ( c[0][k] + c[1][k] ) / 2;
						c[3][k] = c0 > c1 ? ( c[0][k] + 2 * c[1][k] ) / 3 : 0;
					}
					for ( int y = 0; y < 4; y++ )
					{
						for ( int x = 0; x < 4; x++ )
						{
							const int *pc = c[( p[4 + y] >> ( x * 2 ) ) & 3];
							unsigned char *o = s_pPixels + ( (size_t)( by + y ) * w + bx + x ) * 4;
							o[0] = (unsigned char)pc[0]; o[1] = (unsigned char)pc[1]; o[2] = (unsigned char)pc[2]; o[3] = 255;
						}
					}
				}
			}
			s_nW = w; s_nH = h;
		}
	}
	free( pData );
	return bOK;
}

static LRESULT CALLBACK CoverProc( HWND hWnd, UINT nMsg, WPARAM wParam, LPARAM lParam )
{
	switch ( nMsg )
	{
	case WM_PAINT:
		{
			PAINTSTRUCT ps;
			HDC hdc = BeginPaint( hWnd, &ps );
			RECT rc;
			GetClientRect( hWnd, &rc );
			if ( s_pPixels )
			{
				BITMAPINFO bi;
				ZeroMemory( &bi, sizeof( bi ) );
				bi.bmiHeader.biSize = sizeof( bi.bmiHeader );
				bi.bmiHeader.biWidth = s_nW;
				bi.bmiHeader.biHeight = -s_nH;
				bi.bmiHeader.biPlanes = 1;
				bi.bmiHeader.biBitCount = 32;
				SetStretchBltMode( hdc, HALFTONE );
				SetBrushOrgEx( hdc, 0, 0, NULL );
				StretchDIBits( hdc, 0, 0, rc.right, rc.bottom, 0, 0, s_nW, s_nH, s_pPixels, &bi, DIB_RGB_COLORS, SRCCOPY );
			}
			else
				FillRect( hdc, &rc, (HBRUSH)GetStockObject( BLACK_BRUSH ) );
			EndPaint( hWnd, &ps );
			return 0;
		}
	case WM_ERASEBKGND:
		return 1;
	case WM_SETCURSOR:
		SetCursor( NULL );
		return TRUE;
	case WM_CLOSE:
		return 0;
	}
	return DefWindowProcW( hWnd, nMsg, wParam, lParam );
}

struct FindGame_t { DWORD nPid; HWND hWnd; };
static BOOL CALLBACK FindGameProc( HWND hWnd, LPARAM lParam )
{
	FindGame_t *pFind = (FindGame_t *)lParam;
	DWORD nPid = 0;
	GetWindowThreadProcessId( hWnd, &nPid );
	wchar_t szClass[64];
	if ( nPid == pFind->nPid && GetClassNameW( hWnd, szClass, 64 ) && ( !wcscmp( szClass, L"Valve001" ) || !wcscmp( szClass, L"SDL_app" ) ) && IsWindowVisible( hWnd ) )
	{
		pFind->hWnd = hWnd;
		return FALSE;
	}
	return TRUE;
}
static HWND GameWindow( DWORD nPid )
{
	FindGame_t find = { nPid, NULL };
	EnumWindows( FindGameProc, (LPARAM)&find );
	return find.hWnd;
}

// Keeps the picture alive until hObject is signalled or the time is up.
static bool WaitWithPicture( HANDLE hObject, DWORD nMs )
{
	DWORD nStart = GetTickCount();
	for ( ;; )
	{
		MSG msg;
		while ( PeekMessageW( &msg, NULL, 0, 0, PM_REMOVE ) )
			DispatchMessageW( &msg );
		DWORD nGone = GetTickCount() - nStart;
		if ( nGone >= nMs )
			return false;
		DWORD r = MsgWaitForMultipleObjects( hObject ? 1 : 0, hObject ? &hObject : NULL, FALSE, nMs - nGone, QS_ALLINPUT );
		if ( hObject && r == WAIT_OBJECT_0 )
			return true;
		if ( r == WAIT_FAILED )
			return false;
	}
}

int WINAPI WinMain( HINSTANCE hInst, HINSTANCE, LPSTR, int )
{
	int argc = 0;
	wchar_t **argv = CommandLineToArgvW( GetCommandLineW(), &argc );
	if ( !argv || argc < 5 )
		return 1;
	DWORD nOldPid = wcstoul( argv[1], NULL, 10 );

	// The new command line is everything after our first four arguments, untouched.
	const wchar_t *pszNew = GetCommandLineW();
	for ( int i = 0; i < 4; i++ )
	{
		while ( *pszNew == L' ' ) pszNew++;
		bool bQuoted = false;
		for ( ; *pszNew && ( bQuoted || *pszNew != L' ' ); pszNew++ )
			if ( *pszNew == L'"' ) bQuoted = !bQuoted;
	}
	while ( *pszNew == L' ' ) pszNew++;

	HANDLE hOld = OpenProcess( SYNCHRONIZE | PROCESS_TERMINATE, FALSE, nOldPid );

	SetProcessDPIAware();
	LoadPicture( argv[2] );
	HWND hOldWnd = GameWindow( nOldPid );
	MONITORINFO mi;
	mi.cbSize = sizeof( mi );
	POINT ptOrigin = { 0, 0 };
	GetMonitorInfoW( hOldWnd ? MonitorFromWindow( hOldWnd, MONITOR_DEFAULTTOPRIMARY ) : MonitorFromPoint( ptOrigin, MONITOR_DEFAULTTOPRIMARY ), &mi );

	WNDCLASSW wc;
	ZeroMemory( &wc, sizeof( wc ) );
	wc.lpfnWndProc = CoverProc;
	wc.hInstance = hInst;
	wc.lpszClassName = L"GyroLeanSwitch";
	RegisterClassW( &wc );
	HWND hCover = CreateWindowExW( WS_EX_TOPMOST | WS_EX_TOOLWINDOW, wc.lpszClassName, L"Gyro Lean", WS_POPUP,
		mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, NULL, NULL, hInst, NULL );
	ShowWindow( hCover, SW_SHOW );
	SetForegroundWindow( hCover );
	UpdateWindow( hCover );

	// 1) Let the old game close (it saves its settings on the way out).
	if ( hOld )
	{
		if ( !WaitWithPicture( hOld, OLD_GAME_WAIT ) )
		{
			// Stuck while closing. Its settings are already saved by then.
			TerminateProcess( hOld, 0 );
			WaitWithPicture( hOld, 3000 );
		}
		CloseHandle( hOld );
	}
	// The game can put the monitor back to the desktop size as it closes.
	GetMonitorInfoW( MonitorFromWindow( hCover, MONITOR_DEFAULTTOPRIMARY ), &mi );
	SetWindowPos( hCover, HWND_TOPMOST, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_SHOWWINDOW );
	SetForegroundWindow( hCover );
	InvalidateRect( hCover, NULL, FALSE );

	// 2) Start the new one. Going between Half-Life and Half-Life 2 it must not think it's
	// still the old game, so drop what Steam passed along: it works it out by itself.
	if ( GetEnvironmentVariableW( L"GLEAN_OTHER_ENGINE", NULL, 0 ) )
	{
		wchar_t *pszEnv = GetEnvironmentStringsW();
		for ( wchar_t *p = pszEnv; p && *p; p += wcslen( p ) + 1 )
		{
			wchar_t szName[128];
			wchar_t *pEnd = wcschr( p + 1, L'=' );
			if ( !pEnd || pEnd - p >= 128 || ( _wcsnicmp( p, L"Steam", 5 ) && _wcsnicmp( p, L"SDL_", 4 ) && _wcsnicmp( p, L"GLEAN_", 6 ) ) )
				continue;
			wcsncpy( szName, p, pEnd - p );
			szName[pEnd - p] = 0;
			SetEnvironmentVariableW( szName, NULL );
		}
		if ( pszEnv )
			FreeEnvironmentStringsW( pszEnv );
		// Steam puts its overlay in Half-Life even when it's switched off for that game,
		// because we start it and not Steam. This tells the overlay to draw nothing.
		if ( wcsstr( GetCommandLineW(), L"\\hl.exe" ) )
			SetEnvironmentVariableW( L"SteamNoOverlayUIDrawing", L"1" );
	}
	STARTUPINFOW si;
	PROCESS_INFORMATION pi;
	ZeroMemory( &si, sizeof( si ) );
	si.cb = sizeof( si );
	wchar_t *pszCmd = _wcsdup( pszNew );
	if ( !pszCmd || !CreateProcessW( NULL, pszCmd, NULL, NULL, FALSE, 0, NULL, argv[3], &si, &pi ) )
	{
		ShowWindow( hCover, SW_HIDE );
		MessageBoxW( NULL, L"The game couldn't be started again. Open it from your shortcut or from Steam.", L"Gyro Lean", MB_OK | MB_ICONWARNING );
		return 2;
	}
	AllowSetForegroundWindow( pi.dwProcessId );

	// 3) Hand the screen over when its window shows up.
	DWORD nStart = GetTickCount();
	while ( GetTickCount() - nStart < NEW_GAME_WAIT )
	{
		if ( WaitWithPicture( pi.hProcess, 100 ) )
			break;	// it closed again (error box, or the user quit)
		HWND hGame = GameWindow( pi.dwProcessId );
		if ( hGame && IsWindowVisible( hGame ) )
		{
			SetWindowPos( hCover, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE );
			SetForegroundWindow( hGame );
			WaitWithPicture( pi.hProcess, HANDOVER );
			break;
		}
	}
	DestroyWindow( hCover );
	CloseHandle( pi.hThread );
	CloseHandle( pi.hProcess );
	return 0;
}
