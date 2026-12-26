#pragma once
//========= Gyro Lean ========================================================//
//
// Half-Life and Half-Life 2 share sensitivity and the lean, neck and wheel settings;
// buttons, video and everything else stay each game's own. Both games write a
// config.cfg with one 'name "value"' per line. Also built into Half-Life 2.
//
//============================================================================//
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <map>
#include <vector>
#include <utility>

namespace GyroSettings
{
	inline bool Read( const std::string &strPath, std::string &strOut )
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

	// Beside it and swap, so a crash can't leave half a file.
	inline bool Write( const std::string &strPath, const std::string &str )
	{
		const std::string strTemp = strPath + ".new";
		FILE *fp = fopen( strTemp.c_str(), "wb" );
		if ( !fp )
			return false;
		bool bOK = fwrite( str.data(), 1, str.size(), fp ) == str.size();
		bOK = ( fclose( fp ) == 0 ) && bOK;
		if ( bOK && MoveFileExA( strTemp.c_str(), strPath.c_str(), MOVEFILE_REPLACE_EXISTING ) )
			return true;
		DeleteFileA( strTemp.c_str() );
		return false;
	}

	// 0 if it isn't there
	inline ULONGLONG Saved( const std::string &strPath )
	{
		WIN32_FILE_ATTRIBUTE_DATA data;
		if ( !GetFileAttributesExA( strPath.c_str(), GetFileExInfoStandard, &data ) )
			return 0;
		return ( (ULONGLONG)data.ftLastWriteTime.dwHighDateTime << 32 ) | data.ftLastWriteTime.dwLowDateTime;
	}

	inline bool IsShared( const std::string &k )
	{
		return k == "sensitivity" || k == "m_yaw" || k == "m_pitch" || k.compare( 0, 6, "glean_" ) == 0;
	}

	// strOwn with the shared settings of strFrom. Only settings both games have.
	inline std::string Share( const std::string &strFrom, const std::string &strOwn, std::vector< std::pair< std::string, std::string > > *pChanged = NULL )
	{
		std::map< std::string, std::string > from;
		std::string strOut;
		for ( int pass = 0; pass < 2; pass++ )
		{
			const std::string &s = pass ? strOwn : strFrom;
			for ( size_t i = 0; i < s.size(); )
			{
				size_t e = s.find( '\n', i );
				e = e == std::string::npos ? s.size() : e + 1;
				const std::string strLine = s.substr( i, e - i ), k = strLine.substr( 0, strLine.find( ' ' ) );
				i = e;
				const size_t a = strLine.find( '"' ), b = strLine.rfind( '"' );
				const bool bValue = IsShared( k ) && a != std::string::npos && b > a;
				if ( !pass )
				{
					if ( bValue )
						from[k] = strLine.substr( a + 1, b - a - 1 );
					continue;
				}
				if ( bValue && from.count( k ) )
				{
					strOut += k + " \"" + from[k] + "\"" + strLine.substr( b + 1 );
					if ( pChanged )
						pChanged->push_back( std::make_pair( k, from[k] ) );
				}
				else
					strOut += strLine;
			}
		}
		return strOut;
	}
}
