// FontName.h - lettura della tabella 'name' di un file TTF/OTF/TTC (nessuna dipendenza esterna).
// Serve per sapere con quale nome GDI vedra' il font dopo AddFontResourceEx().
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace cdt
{

struct FontFileInfo
{
	std::u16string family;    // nameID 1 (famiglia "legacy", quella usata da GDI)
	std::u16string subfamily; // nameID 2 (Regular / Bold / Italic / Bold Italic)
	int            weight = 400;
	bool           italic = false;
};

namespace detail
{
inline bool rd16( const uint8_t* d, size_t n, size_t off, uint32_t& v )
{
	if( off + 2 > n )
		return false;
	v = ( (uint32_t)d[ off ] << 8 ) | d[ off + 1 ];
	return true;
}
inline bool rd32( const uint8_t* d, size_t n, size_t off, uint32_t& v )
{
	if( off + 4 > n )
		return false;
	v = ( (uint32_t)d[ off ] << 24 ) | ( (uint32_t)d[ off + 1 ] << 16 ) | ( (uint32_t)d[ off + 2 ] << 8 ) | d[ off + 3 ];
	return true;
}
inline bool containsNoCase( const std::u16string& s, const char* needle )
{
	std::u16string low;
	for( char16_t c : s )
		low.push_back( ( c >= u'A' && c <= u'Z' ) ? (char16_t)( c + 32 ) : c );
	std::u16string n;
	for( const char* p = needle; *p; ++p )
		n.push_back( (char16_t)*p );
	return low.find( n ) != std::u16string::npos;
}
}// namespace detail

inline bool parseFontFile( const uint8_t* d, size_t n, FontFileInfo& out )
{
	using namespace detail;
	uint32_t tag = 0;
	if( !rd32( d, n, 0, tag ) )
		return false;

	size_t base = 0;
	if( tag == 0x74746366 /* 'ttcf' */ )
	{
		uint32_t first = 0;
		if( !rd32( d, n, 12, first ) )
			return false;
		base = first;
	}

	uint32_t numTables = 0;
	if( !rd16( d, n, base + 4, numTables ) )
		return false;

	uint32_t nameOff = 0, nameLen = 0;
	bool     found = false;
	for( uint32_t i = 0; i < numTables; ++i )
	{
		size_t   rec = base + 12 + (size_t)i * 16;
		uint32_t t = 0, off = 0, len = 0;
		if( !rd32( d, n, rec, t ) || !rd32( d, n, rec + 8, off ) || !rd32( d, n, rec + 12, len ) )
			return false;
		if( t == 0x6e616d65 /* 'name' */ )
		{
			nameOff = off;
			nameLen = len;
			found   = true;
			break;
		}
	}
	if( !found || (size_t)nameOff + nameLen > n )
		return false;

	uint32_t count = 0, strOff = 0;
	if( !rd16( d, n, nameOff + 2, count ) || !rd16( d, n, nameOff + 4, strOff ) )
		return false;

	auto getName = [ & ]( uint32_t wantedId, std::u16string& result ) -> bool {
		int bestScore = -1;
		for( uint32_t i = 0; i < count; ++i )
		{
			size_t   r = (size_t)nameOff + 6 + (size_t)i * 12;
			uint32_t plat = 0, enc = 0, lang = 0, id = 0, len = 0, off = 0;
			if( !rd16( d, n, r, plat ) || !rd16( d, n, r + 2, enc ) || !rd16( d, n, r + 4, lang ) || !rd16( d, n, r + 6, id ) || !rd16( d, n, r + 8, len ) || !rd16( d, n, r + 10, off ) )
				return false;
			if( id != wantedId )
				continue;
			int score = -1;
			if( plat == 3 && ( enc == 1 || enc == 10 ) )
				score = ( lang == 0x409 ) ? 4 : 3;
			else if( plat == 0 )
				score = 2;
			else if( plat == 1 )
				score = 1;
			if( score <= bestScore )
				continue;
			size_t s = (size_t)nameOff + strOff + off;
			if( s + len > n )
				continue;
			std::u16string str;
			if( plat == 1 )
			{
				for( uint32_t k = 0; k < len; ++k )
					str.push_back( (char16_t)d[ s + k ] );
			}
			else
			{
				for( uint32_t k = 0; k + 1 < len; k += 2 )
					str.push_back( (char16_t)( ( d[ s + k ] << 8 ) | d[ s + k + 1 ] ) );
			}
			if( str.empty() )
				continue;
			result    = str;
			bestScore = score;
		}
		return bestScore >= 0;
	};

	if( !getName( 1, out.family ) )
		return false;
	getName( 2, out.subfamily );

	out.weight = detail::containsNoCase( out.subfamily, "bold" ) ? 700 : 400;
	out.italic = detail::containsNoCase( out.subfamily, "italic" ) || detail::containsNoCase( out.subfamily, "oblique" );
	return true;
}

}// namespace cdt
