// Test della logica del countdown. Uso: test_core [percorso_font.ttf]
#include "../src/CountdownCore.h"
#include "../src/FontName.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

static int g_failed = 0;
#define CHECK( cond )                                                           \
	do                                                                          \
	{                                                                           \
		if( !( cond ) )                                                         \
		{                                                                       \
			std::printf( "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond );       \
			++g_failed;                                                         \
		}                                                                       \
	} while( 0 )

using namespace cdt;

static void testParse()
{
	long s = -1;
	CHECK( parseTime( "00:10:00", s ) && s == 600 );
	CHECK( parseTime( "10:00", s ) && s == 600 );
	CHECK( parseTime( "90", s ) && s == 90 );
	CHECK( parseTime( " 01:02:03 ", s ) && s == 3723 );
	CHECK( parseTime( "\"00:01:00\"", s ) && s == 60 );
	CHECK( parseTime( "90:00", s ) && s == 5400 );
	CHECK( parseTime( "0", s ) && s == 0 );
	CHECK( parseTime( "99:59:59", s ) && s == kMaxSeconds );
	CHECK( parseTime( "500:00:00", s ) && s == kMaxSeconds ); // limitato
	long keep = 1234;
	CHECK( !parseTime( "", keep ) && keep == 1234 );
	CHECK( !parseTime( "abc", keep ) );
	CHECK( !parseTime( "1::2", keep ) );
	CHECK( !parseTime( "1:2:3:4", keep ) );
	CHECK( !parseTime( "-5", keep ) );
	CHECK( !parseTime( "1.5", keep ) );
	CHECK( keep == 1234 );
}

static void testFormat()
{
	CHECK( formatHMS( 0 ) == "00:00:00" );
	CHECK( formatHMS( 600 ) == "00:10:00" );
	CHECK( formatHMS( 3723 ) == "01:02:03" );
	CHECK( formatHMS( kMaxSeconds ) == "99:59:59" );
	CHECK( formatHMS( -5 ) == "00:00:00" );
	CHECK( formatHMS( kMaxSeconds + 100 ) == "99:59:59" );
}

static void testCountdown()
{
	const long D = 600, T = 60;
	// parte dal valore impostato
	CHECK( evaluate( 0.0, D, T, BLINK_BOTH ).displaySeconds == 600 );
	CHECK( evaluate( 0.4, D, T, BLINK_BOTH ).displaySeconds == 600 );
	CHECK( evaluate( 1.0, D, T, BLINK_BOTH ).displaySeconds == 599 );
	CHECK( evaluate( 599.5, D, T, BLINK_OFF ).displaySeconds == 1 );
	// arriva a zero e si ferma, mai negativo
	CHECK( evaluate( 600.0, D, T, BLINK_OFF ).displaySeconds == 0 );
	CHECK( evaluate( 600.001, D, T, BLINK_OFF ).displaySeconds == 0 );
	CHECK( evaluate( 100000.0, D, T, BLINK_OFF ).displaySeconds == 0 );
	// durata 0
	CHECK( evaluate( 0.0, 0, T, BLINK_OFF ).displaySeconds == 0 );
}

static void testBlink()
{
	const long D = 600, T = 60;
	// esempio della specifica: a 01:00 il lampeggio si attiva
	CHECK( !evaluate( 539.9, D, T, BLINK_BOTH ).blinkActive ); // 01:01 mostrato
	CHECK( evaluate( 540.0, D, T, BLINK_BOTH ).displaySeconds == 60 );
	CHECK( evaluate( 540.0, D, T, BLINK_BOTH ).blinkActive );
	CHECK( evaluate( 599.0, D, T, BLINK_BOTH ).blinkActive );
	CHECK( evaluate( 700.0, D, T, BLINK_BOTH ).blinkActive ); // dopo lo zero continua ad avvisare

	// OFF: mai lampeggio, mai alterazioni
	for( double e = 0; e < 700; e += 0.25 )
	{
		Frame f = evaluate( e, D, T, BLINK_OFF );
		CHECK( !f.blinkActive && !f.backgroundAlert && f.digitsVisible );
	}
	// prima della soglia nessuna alterazione, in qualsiasi modalita'
	for( int m = 0; m < 4; ++m )
		for( double e = 0; e < 539.9; e += 0.25 )
		{
			Frame f = evaluate( e, D, T, m );
			CHECK( !f.backgroundAlert && f.digitsVisible );
		}

	// fase: prima meta' del secondo normale, seconda meta' "allarme"
	Frame a = evaluate( 541.25, D, T, BLINK_BACKGROUND );
	Frame b = evaluate( 541.75, D, T, BLINK_BACKGROUND );
	CHECK( !a.backgroundAlert && a.digitsVisible );
	CHECK( b.backgroundAlert && b.digitsVisible ); // solo sfondo: le cifre restano visibili

	Frame c = evaluate( 541.25, D, T, BLINK_TIMER );
	Frame d = evaluate( 541.75, D, T, BLINK_TIMER );
	CHECK( c.digitsVisible && !c.backgroundAlert );
	CHECK( !d.digitsVisible && !d.backgroundAlert ); // solo timer: sfondo invariato

	Frame e1 = evaluate( 541.25, D, T, BLINK_BOTH );
	Frame e2 = evaluate( 541.75, D, T, BLINK_BOTH );
	CHECK( e1.digitsVisible && !e1.backgroundAlert );
	CHECK( !e2.digitsVisible && e2.backgroundAlert );

	// soglia 0 = lampeggio disattivato; soglia >= durata = lampeggio da subito
	CHECK( !evaluate( 599.0, D, 0, BLINK_BOTH ).blinkActive );
	CHECK( evaluate( 0.0, D, 9999, BLINK_BOTH ).blinkActive );
	CHECK( evaluate( 0.75, D, 9999, BLINK_BACKGROUND ).backgroundAlert );

	// la fase e' agganciata al cambio cifre: all'istante in cui cambia il numero si e' in fase "normale"
	for( long k = 1; k < 10; ++k )
	{
		Frame f = evaluate( 560.0 + k, D, T, BLINK_BOTH );
		CHECK( !f.backgroundAlert && f.digitsVisible );
	}
}

static void testContrast()
{
	float black[ 3 ] = { 0, 0, 0 }, white[ 3 ] = { 1, 1, 1 }, red[ 3 ] = { 1, 0, 0 }, yellow[ 3 ] = { 1, 1, 0 }, out[ 3 ];
	contrastColor( black, out );
	CHECK( out[ 0 ] == 1.0f );
	contrastColor( white, out );
	CHECK( out[ 0 ] == 0.0f );
	contrastColor( red, out );
	CHECK( out[ 0 ] == 1.0f );
	contrastColor( yellow, out );
	CHECK( out[ 0 ] == 0.0f );
}

static void testFont( const char* path )
{
	std::ifstream f( path, std::ios::binary );
	CHECK( f.good() );
	std::vector< uint8_t > data( ( std::istreambuf_iterator< char >( f ) ), std::istreambuf_iterator< char >() );
	FontFileInfo info;
	bool         ok = parseFontFile( data.data(), data.size(), info );
	CHECK( ok );
	std::string fam( info.family.begin(), info.family.end() ), sub( info.subfamily.begin(), info.subfamily.end() );
	std::printf( "  font: family='%s' subfamily='%s' weight=%d italic=%d\n", fam.c_str(), sub.c_str(), info.weight, (int)info.italic );
	CHECK( !fam.empty() );

	// file troncato / spazzatura: niente crash, niente successo
	FontFileInfo bad;
	CHECK( !parseFontFile( data.data(), 10, bad ) );
	std::vector< uint8_t > junk( 4096, 0xAB );
	CHECK( !parseFontFile( junk.data(), junk.size(), bad ) );
}

int main( int argc, char** argv )
{
	testParse();
	testFormat();
	testCountdown();
	testBlink();
	testContrast();
	if( argc > 1 )
		testFont( argv[ 1 ] );
	else
		std::printf( "  (test font saltato: nessun file passato)\n" );

	if( g_failed )
	{
		std::printf( "%d CONTROLLI FALLITI\n", g_failed );
		return 1;
	}
	std::printf( "tutti i test superati\n" );
	return 0;
}
