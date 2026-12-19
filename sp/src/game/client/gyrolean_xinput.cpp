//========= Gyro Lean for Half-Life 2 (Mapbase / Source SDK 2013) ============//
//
// Reads the left and right triggers straight from Windows (XInput), so the
// lean gets each trigger on its own (the engine merges both triggers into one
// axis, which loses the direction). Built without the precompiled header so
// windows.h can't clash with Source headers; nothing from Source is included.
//
//=============================================================================//

#if defined( _WIN32 ) && !defined( _X360 )

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace
{
	struct GL_XINPUT_GAMEPAD
	{
		WORD  wButtons;
		BYTE  bLeftTrigger;
		BYTE  bRightTrigger;
		SHORT sThumbLX;
		SHORT sThumbLY;
		SHORT sThumbRX;
		SHORT sThumbRY;
	};
	struct GL_XINPUT_STATE
	{
		DWORD dwPacketNumber;
		GL_XINPUT_GAMEPAD Gamepad;
	};
	typedef DWORD ( WINAPI *XInputGetStateFn )( DWORD, GL_XINPUT_STATE * );

	XInputGetStateFn s_pfnGetState = NULL;
	bool s_bTriedLoad = false;

	void LoadXInput()
	{
		if ( s_bTriedLoad )
			return;
		s_bTriedLoad = true;
		const char *dlls[] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
		for ( int i = 0; i < 3 && !s_pfnGetState; i++ )
		{
			HMODULE h = LoadLibraryA( dlls[i] );
			if ( h )
				s_pfnGetState = (XInputGetStateFn)GetProcAddress( h, "XInputGetState" );
		}
	}
}

// Fills left/right trigger (0..1) of the first connected XInput controller at
// or after nPreferred (0-3). Returns false if XInput or a controller is missing.
bool GyroLean_ReadXInputTriggers( int nPreferred, float *pflLeft, float *pflRight )
{
	LoadXInput();
	if ( !s_pfnGetState )
		return false;

	for ( int n = 0; n < 4; n++ )
	{
		DWORD idx = (DWORD)( ( nPreferred + n ) & 3 );
		GL_XINPUT_STATE state;
		ZeroMemory( &state, sizeof( state ) );
		if ( s_pfnGetState( idx, &state ) == ERROR_SUCCESS )
		{
			*pflLeft = state.Gamepad.bLeftTrigger / 255.0f;
			*pflRight = state.Gamepad.bRightTrigger / 255.0f;
			return true;
		}
	}
	return false;
}

// Fills the right stick (-1..1, +y = up) of the first connected XInput
// controller at or after nPreferred. Returns false if none is found.
bool GyroLean_ReadXInputRightStick( int nPreferred, float *pflX, float *pflY )
{
	LoadXInput();
	if ( !s_pfnGetState )
		return false;

	for ( int n = 0; n < 4; n++ )
	{
		DWORD idx = (DWORD)( ( nPreferred + n ) & 3 );
		GL_XINPUT_STATE state;
		ZeroMemory( &state, sizeof( state ) );
		if ( s_pfnGetState( idx, &state ) == ERROR_SUCCESS )
		{
			*pflX = state.Gamepad.sThumbRX / 32767.0f;
			*pflY = state.Gamepad.sThumbRY / 32767.0f;
			return true;
		}
	}
	return false;
}

bool GyroLean_ReadXInputLeftStick( int nPreferred, float *pflX, float *pflY )
{
	LoadXInput();
	if ( !s_pfnGetState )
		return false;

	for ( int n = 0; n < 4; n++ )
	{
		DWORD idx = (DWORD)( ( nPreferred + n ) & 3 );
		GL_XINPUT_STATE state;
		ZeroMemory( &state, sizeof( state ) );
		if ( s_pfnGetState( idx, &state ) == ERROR_SUCCESS )
		{
			*pflX = state.Gamepad.sThumbLX / 32767.0f;
			*pflY = state.Gamepad.sThumbLY / 32767.0f;
			return true;
		}
	}
	return false;
}

#else

bool GyroLean_ReadXInputLeftStick( int, float *, float * ) { return false; }

bool GyroLean_ReadXInputTriggers( int, float *, float * )
{
	return false;
}

bool GyroLean_ReadXInputRightStick( int, float *, float * )
{
	return false;
}

#endif
