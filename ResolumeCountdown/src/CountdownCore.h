// CountdownCore.h - logica pura del countdown (nessuna dipendenza da OpenGL/Windows/FFGL).
// Compilabile e testabile su qualsiasi piattaforma.
#pragma once
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace cdt
{

enum BlinkMode
{
	BLINK_OFF        = 0,
	BLINK_BACKGROUND = 1,
	BLINK_TIMER      = 2,
	BLINK_BOTH       = 3
};

// Massimo valore visualizzabile con il formato HH:MM:SS a due cifre per le ore.
constexpr long kMaxSeconds = 99L * 3600L + 59L * 60L + 59L;

// Il lampeggio ha periodo 1 s: prima meta' "normale", seconda meta' "allarme".
// La fase e' agganciata al cambio delle cifre (la durata e' sempre in secondi interi).
constexpr double kBlinkPeriodSeconds = 1.0;

// Interpreta "HH:MM:SS", "MM:SS" oppure "SS" (campi numerici, spazi ignorati).
// Non impone limiti 0-59 sui campi: "90:00" = 90 minuti, "100" = 100 secondi.
// Il risultato e' limitato a 99:59:59. Restituisce false se il testo non e' valido.
inline bool parseTime( const std::string& text, long& outSeconds )
{
	size_t b = text.find_first_not_of( " \t\r\n\"'" );
	if( b == std::string::npos )
		return false;
	size_t e = text.find_last_not_of( " \t\r\n\"'" );
	std::string t = text.substr( b, e - b + 1 );

	std::vector< long long > fields;
	std::string cur;
	for( size_t i = 0; i <= t.size(); ++i )
	{
		if( i == t.size() || t[ i ] == ':' )
		{
			if( cur.empty() )
				return false;
			fields.push_back( std::stoll( cur ) );
			cur.clear();
		}
		else if( t[ i ] >= '0' && t[ i ] <= '9' )
		{
			cur.push_back( t[ i ] );
			if( cur.size() > 9 )
				return false;
		}
		else if( t[ i ] == ' ' || t[ i ] == '\t' )
		{
			continue;
		}
		else
		{
			return false;
		}
	}
	if( fields.empty() || fields.size() > 3 )
		return false;

	long long total = 0;
	for( long long f : fields )
		total = total * 60 + f;
	if( total > kMaxSeconds )
		total = kMaxSeconds;
	outSeconds = (long)total;
	return true;
}

inline std::string formatHMS( long totalSeconds )
{
	if( totalSeconds < 0 )
		totalSeconds = 0;
	if( totalSeconds > kMaxSeconds )
		totalSeconds = kMaxSeconds;
	char buf[ 16 ];
	std::snprintf( buf, sizeof( buf ), "%02ld:%02ld:%02ld", totalSeconds / 3600, ( totalSeconds / 60 ) % 60, totalSeconds % 60 );
	return buf;
}

struct Frame
{
	long displaySeconds;  // valore da mostrare (mai negativo)
	bool blinkActive;     // soglia raggiunta e modalita' != OFF
	bool backgroundAlert; // lo sfondo deve usare il colore di lampeggio
	bool digitsVisible;   // le cifre devono essere visibili
};

// elapsed   : secondi trascorsi dall'avvio (puo' superare la durata: il tempo mostrato resta 0)
// duration  : durata iniziale in secondi interi
// threshold : il lampeggio inizia quando il tempo residuo e' <= threshold (0 = lampeggio disattivato)
inline Frame evaluate( double elapsed, long duration, long threshold, int mode )
{
	if( elapsed < 0.0 )
		elapsed = 0.0;
	double remaining = (double)duration - elapsed;
	if( remaining < 0.0 )
		remaining = 0.0;

	Frame f;
	f.displaySeconds = (long)std::ceil( remaining );
	f.blinkActive    = ( mode != BLINK_OFF ) && ( threshold > 0 ) && ( remaining <= (double)threshold );

	bool alt = f.blinkActive && std::fmod( elapsed, kBlinkPeriodSeconds ) >= 0.5 * kBlinkPeriodSeconds;

	f.backgroundAlert = alt && ( mode == BLINK_BACKGROUND || mode == BLINK_BOTH );
	f.digitsVisible   = !( alt && ( mode == BLINK_TIMER || mode == BLINK_BOTH ) );
	return f;
}

// Il colore delle cifre non e' un parametro: nero o bianco in base alla luminanza dello sfondo mostrato.
inline void contrastColor( const float bg[ 3 ], float out[ 3 ] )
{
	float lum = 0.2126f * bg[ 0 ] + 0.7152f * bg[ 1 ] + 0.0722f * bg[ 2 ];
	float v   = lum > 0.5f ? 0.0f : 1.0f;
	out[ 0 ] = out[ 1 ] = out[ 2 ] = v;
}

}// namespace cdt
