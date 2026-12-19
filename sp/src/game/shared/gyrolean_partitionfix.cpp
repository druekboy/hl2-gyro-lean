//========= Gyro Lean for Half-Life 2 (Mapbase / Source SDK 2013) ============//
//
// Works around an engine bug in Source SDK Base 2013 Singleplayer that crashed
// level changes (d1_trainstation_04 -> 05).
//
// The engine's spatial partition keeps a pool of "query contexts" that it reuses
// for every trace and entity search. Each context holds a visit-mark array for
// the map's displacements, sized for the map that was loaded when the context
// was set up. The engine only re-sizes a context when the partition's handle
// count changes, not when a new map with more displacements loads. Reused on
// the next map, the array is too small (or missing): searches read and write
// past its end, corrupting memory and crashing during the load or soon after.
//
// Fix: after each map loads (LevelInitPreEntity), mark every pooled context as
// stale so the engine re-sizes it for the current map the next time it is used.
// No engine code is changed. If the engine build doesn't match the pattern below
// nothing is touched.
//
// Built without the precompiled header so windows.h can't clash with Source
// headers; nothing from Source is included.
//
//=============================================================================//

#if defined( _WIN32 ) && !defined( _X360 )

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>

namespace
{
	// "Get query context" in engine.dll:
	//   mov ecx, <pool>       b9 ?? ?? ?? ??
	//   call <pop>            e8 ?? ?? ?? ??
	//   test eax,eax          85 c0
	//   je +18                74 18
	//   mov ecx,[g_pMemAlloc] 8b 0d ?? ?? ?? ??
	//   mov ebx,[eax+4]       8b 58 04
	//   and eax,-4            83 e0 fc
	const unsigned char s_Pattern[] = {
		0xb9, 0, 0, 0, 0, 0xe8, 0, 0, 0, 0, 0x85, 0xc0, 0x74, 0x18,
		0x8b, 0x0d, 0, 0, 0, 0, 0x8b, 0x58, 0x04, 0x83, 0xe0, 0xfc };
	const char s_Mask[] = "x????x????xxxxxx????xxxxxx";

	// ...followed 0x44 bytes later by the staleness check:
	//   mov eax,[<handle count>]  a1 ?? ?? ?? ??
	//   lea esi,[ebx+134h]        8d b3 34 01 00 00
	//   inc eax                   40
	//   cmp [esi],eax             39 06
	const unsigned char s_Check[] = { 0x8d, 0xb3, 0x34, 0x01, 0x00, 0x00, 0x40, 0x39, 0x06 };

	const int CONTEXT_STALE_OFFSET = 0x134;	// handle count the context was sized for

	void **s_ppPoolHead = NULL;
	bool s_bLookedUp = false;
	bool s_bFound = false;

	bool MatchAt( const unsigned char *p )
	{
		for ( int i = 0; i < (int)sizeof( s_Pattern ); i++ )
		{
			if ( s_Mask[i] == 'x' && p[i] != s_Pattern[i] )
				return false;
		}
		return memcmp( p + 0x44 + 5, s_Check, sizeof( s_Check ) ) == 0 && p[0x44] == 0xa1;
	}

	void LookUp()
	{
		s_bLookedUp = true;
		HMODULE hEngine = GetModuleHandleA( "engine.dll" );
		if ( !hEngine )
			return;
		const unsigned char *pBase = (const unsigned char *)hEngine;
		const IMAGE_DOS_HEADER *pDos = (const IMAGE_DOS_HEADER *)pBase;
		const IMAGE_NT_HEADERS *pNt = (const IMAGE_NT_HEADERS *)( pBase + pDos->e_lfanew );
		const IMAGE_SECTION_HEADER *pSec = IMAGE_FIRST_SECTION( pNt );
		for ( int s = 0; s < pNt->FileHeader.NumberOfSections; s++, pSec++ )
		{
			if ( memcmp( pSec->Name, ".text", 5 ) != 0 )
				continue;
			const unsigned char *p = pBase + pSec->VirtualAddress;
			const unsigned char *pEnd = p + pSec->Misc.VirtualSize - 0x60;
			const unsigned char *pHit = NULL;
			int nHits = 0;
			for ( ; p < pEnd; p++ )
			{
				if ( *p == 0xb9 && MatchAt( p ) )
				{
					pHit = p;
					nHits++;
				}
			}
			if ( nHits == 1 )
			{
				s_ppPoolHead = *(void ***)( pHit + 1 );
				s_bFound = true;
			}
			return;
		}
	}
}

// Returns how many pooled contexts were marked stale, or -1 if the engine
// didn't match (nothing touched).
int GyroLean_ResetPartitionQueryContexts()
{
	if ( !s_bLookedUp )
		LookUp();
	if ( !s_bFound )
		return -1;

	int nReset = 0;
	__try
	{
		// Lock-free list: { head, sequence }. Node: [0] next, [4] context.
		const unsigned char *pNode = (const unsigned char *)*s_ppPoolHead;
		while ( pNode && nReset < 4096 )
		{
			unsigned char *pContext = *(unsigned char **)( pNode + 4 );
			if ( pContext )
			{
				*(int *)( pContext + CONTEXT_STALE_OFFSET ) = 0;
				nReset++;
			}
			pNode = *(const unsigned char **)pNode;
		}
	}
	__except ( EXCEPTION_EXECUTE_HANDLER )
	{
		return -2;
	}
	return nReset;
}

#else

int GyroLean_ResetPartitionQueryContexts() { return -1; }

#endif
