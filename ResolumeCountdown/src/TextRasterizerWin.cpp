#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "TextRasterizerWin.h"
#include <algorithm>
#include <cstring>

struct TextRasterizer::Impl
{
	HDC     dc   = nullptr;
	HBITMAP dib  = nullptr;
	HGDIOBJ oldBitmap = nullptr;
	HFONT   font = nullptr;
	HGDIOBJ oldFont   = nullptr;
	void*   bits = nullptr;
	int     w = 0, h = 0;

	int digitCell = 0, colonCell = 0;
	int digitW[ 10 ] = {};
	int colonW       = 0;
	int originX = 0, originY = 0;

	~Impl() { releaseAll(); }

	void releaseFont()
	{
		if( font )
		{
			SelectObject( dc, oldFont );
			DeleteObject( font );
			font    = nullptr;
			oldFont = nullptr;
		}
	}

	void releaseSurface()
	{
		if( dib )
		{
			SelectObject( dc, oldBitmap );
			DeleteObject( dib );
			dib       = nullptr;
			oldBitmap = nullptr;
			bits      = nullptr;
		}
	}

	void releaseAll()
	{
		if( dc )
		{
			releaseFont();
			releaseSurface();
			DeleteDC( dc );
			dc = nullptr;
		}
	}

	bool ensureSurface( int width, int height )
	{
		if( !dc )
		{
			dc = CreateCompatibleDC( nullptr );
			if( !dc )
				return false;
		}
		if( dib && w == width && h == height )
			return true;

		releaseFont(); // il font viene riselezionato dopo
		releaseSurface();

		BITMAPINFO bmi;
		std::memset( &bmi, 0, sizeof( bmi ) );
		bmi.bmiHeader.biSize        = sizeof( BITMAPINFOHEADER );
		bmi.bmiHeader.biWidth       = width;
		bmi.bmiHeader.biHeight      = -height; // top-down: riga 0 = alto
		bmi.bmiHeader.biPlanes      = 1;
		bmi.bmiHeader.biBitCount    = 32;
		bmi.bmiHeader.biCompression = BI_RGB;
		dib = CreateDIBSection( dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0 );
		if( !dib || !bits )
			return false;
		oldBitmap = SelectObject( dc, dib );
		w         = width;
		h         = height;
		return true;
	}

	bool selectFont( const std::wstring& face, int weight, bool italic, int emPixels )
	{
		releaseFont();
		font = CreateFontW( -emPixels, 0, 0, 0, weight, italic ? TRUE : FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
		                    CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face.c_str() );
		if( !font )
			return false;
		oldFont = SelectObject( dc, font );
		return true;
	}

	void measure()
	{
		digitCell = 0;
		for( int i = 0; i < 10; ++i )
		{
			int cw = 0;
			GetCharWidth32W( dc, (UINT)( L'0' + i ), (UINT)( L'0' + i ), &cw );
			digitW[ i ] = cw;
			digitCell   = std::max( digitCell, cw );
		}
		colonW = 0;
		GetCharWidth32W( dc, (UINT)L':', (UINT)L':', &colonW );
		colonCell = colonW;
	}

	int totalWidthHHMMSS() const { return 6 * digitCell + 2 * colonCell; }

	int cellFor( char c ) const
	{
		if( c >= '0' && c <= '9' )
			return digitCell;
		if( c == ':' )
			return colonCell;
		return digitCell;
	}

	int glyphWidth( char c ) const
	{
		if( c >= '0' && c <= '9' )
			return digitW[ c - '0' ];
		if( c == ':' )
			return colonW;
		return digitCell;
	}

	void clearSurface() { std::memset( bits, 0, (size_t)w * (size_t)h * 4 ); }

	void drawString( const std::string& text, int x, int y )
	{
		SetBkMode( dc, TRANSPARENT );
		SetTextColor( dc, RGB( 255, 255, 255 ) );
		SetTextAlign( dc, TA_LEFT | TA_TOP );
		for( char c : text )
		{
			int      cell = cellFor( c );
			int      gw   = glyphWidth( c );
			wchar_t  wc   = (wchar_t)(unsigned char)c;
			TextOutW( dc, x + ( cell - gw ) / 2, y, &wc, 1 );
			x += cell;
		}
		GdiFlush();
	}
};

TextRasterizer::TextRasterizer() : impl_( new Impl ) {}
TextRasterizer::~TextRasterizer() { delete impl_; }

bool TextRasterizer::configure( const std::wstring& faceName, int weight, bool italic, int width, int height )
{
	Impl& s = *impl_;
	if( width <= 0 || height <= 0 )
		return false;
	if( !s.ensureSurface( width, height ) )
		return false;

	// 1) misura a corpo di riferimento (100 px) per stimare la dimensione che entra nella superficie
	if( !s.selectFont( faceName, weight, italic, 100 ) )
		return false;
	s.measure();
	int total100 = s.totalWidthHHMMSS();
	if( total100 <= 0 )
		return false;

	double em = std::min( 0.90 * width * 100.0 / total100, 0.70 * height );
	em        = std::max( em, 8.0 );

	// 2) misura esatta al corpo scelto, eventuale correzione se sborda
	if( !s.selectFont( faceName, weight, italic, (int)em ) )
		return false;
	s.measure();
	int total = s.totalWidthHHMMSS();
	if( total > 0.92 * width )
	{
		em = std::max( 8.0, em * ( 0.92 * width ) / total );
		if( !s.selectFont( faceName, weight, italic, (int)em ) )
			return false;
		s.measure();
		total = s.totalWidthHHMMSS();
	}

	// 3) centratura ottica: disegna "00:00:00", trova il riquadro dell'inchiostro e centra quello
	TEXTMETRICW tm;
	GetTextMetricsW( s.dc, &tm );
	int ox = ( width - total ) / 2;
	int oy = ( height - tm.tmHeight ) / 2;

	s.clearSurface();
	s.drawString( "00:00:00", ox, oy );

	int minX = width, maxX = -1, minY = height, maxY = -1;
	const uint8_t* px = static_cast< const uint8_t* >( s.bits );
	for( int y = 0; y < height; ++y )
	{
		const uint8_t* row = px + (size_t)y * width * 4;
		for( int x = 0; x < width; ++x )
		{
			if( row[ x * 4 + 2 ] > 8 )
			{
				minX = std::min( minX, x );
				maxX = std::max( maxX, x );
				minY = std::min( minY, y );
				maxY = std::max( maxY, y );
			}
		}
	}
	if( maxX >= minX && maxY >= minY )
	{
		ox += width / 2 - ( minX + maxX ) / 2;
		oy += height / 2 - ( minY + maxY ) / 2;
	}
	s.originX = ox;
	s.originY = oy;
	return true;
}

void TextRasterizer::render( const std::string& text, std::vector< uint8_t >& mask )
{
	Impl& s = *impl_;
	if( !s.bits || !s.font )
		return;
	s.clearSurface();
	s.drawString( text, s.originX, s.originY );

	const size_t   count = (size_t)s.w * (size_t)s.h;
	const uint8_t* src   = static_cast< const uint8_t* >( s.bits );
	mask.resize( count );
	for( size_t i = 0; i < count; ++i )
		mask[ i ] = src[ i * 4 + 2 ]; // canale R = copertura (testo bianco su nero, antialias in scala di grigi)
}
