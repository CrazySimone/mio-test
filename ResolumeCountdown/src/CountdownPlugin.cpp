// Countdown Timer - sorgente FFGL 2.x per Resolume Arena (Windows x64).
//
// Architettura: plugin FFGL di tipo FF_SOURCE. Il testo viene rasterizzato con GDI su una maschera 8 bit
// (una volta al secondo, solo quando cambia il numero) e caricato come texture; ogni frame viene
// disegnato un unico triangolo a schermo intero con uno shader che miscela sfondo e cifre.
// Resolume usa un contesto OpenGL core profile: niente funzioni legacy, shader #version 410 core.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <GL/glew.h>
#include <windows.h>

#include <FFGLSDK.h>

#include "CountdownCore.h"
#include "FontName.h"
#include "TextRasterizerWin.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

namespace
{

// ---- indici dei parametri (ordine mostrato in Resolume) -----------------------------------------
enum ParamIndex : unsigned int
{
	P_FONT = 0,
	P_FONT_FILE,
	P_DURATION,
	P_BG_R,
	P_BG_G,
	P_BG_B,
	P_BLINK_MODE,
	P_BLINK_R,
	P_BLINK_G,
	P_BLINK_B,
	P_THRESHOLD,
	P_RESTART,
	P_COUNT
};

// ---- utilita' stringhe --------------------------------------------------------------------------
std::wstring widen( const std::string& s )
{
	if( s.empty() )
		return std::wstring();
	int n = MultiByteToWideChar( CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0 );
	if( n <= 0 )
		return std::wstring();
	std::wstring w( (size_t)n, L'\0' );
	MultiByteToWideChar( CP_UTF8, 0, s.data(), (int)s.size(), &w[ 0 ], n );
	return w;
}

std::string narrow( const std::wstring& w )
{
	if( w.empty() )
		return std::string();
	int n = WideCharToMultiByte( CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr );
	if( n <= 0 )
		return std::string();
	std::string s( (size_t)n, '\0' );
	WideCharToMultiByte( CP_UTF8, 0, w.data(), (int)w.size(), &s[ 0 ], n, nullptr, nullptr );
	return s;
}

std::string trimPath( const std::string& s )
{
	size_t b = s.find_first_not_of( " \t\r\n\"" );
	if( b == std::string::npos )
		return std::string();
	size_t e = s.find_last_not_of( " \t\r\n\"" );
	return s.substr( b, e - b + 1 );
}

// ---- font installati ----------------------------------------------------------------------------
int CALLBACK enumFontProc( const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM lp )
{
	auto* out = reinterpret_cast< std::vector< std::wstring >* >( lp );
	if( lf->lfFaceName[ 0 ] == L'@' || lf->lfCharSet == SYMBOL_CHARSET )
		return 1; // salta i font verticali e i font di simboli (senza cifre leggibili)
	out->push_back( lf->lfFaceName );
	return 1;
}

std::vector< std::wstring > listInstalledFonts()
{
	std::vector< std::wstring > fonts;
	HDC                         dc = GetDC( nullptr );
	if( dc )
	{
		LOGFONTW lf;
		std::memset( &lf, 0, sizeof( lf ) );
		lf.lfCharSet = DEFAULT_CHARSET;
		EnumFontFamiliesExW( dc, &lf, enumFontProc, reinterpret_cast< LPARAM >( &fonts ), 0 );
		ReleaseDC( nullptr, dc );
	}
	std::sort( fonts.begin(), fonts.end(), []( const std::wstring& a, const std::wstring& b ) { return lstrcmpiW( a.c_str(), b.c_str() ) < 0; } );
	fonts.erase( std::unique( fonts.begin(), fonts.end(), []( const std::wstring& a, const std::wstring& b ) { return lstrcmpiW( a.c_str(), b.c_str() ) == 0; } ), fonts.end() );
	if( fonts.size() > 1000 )
		fonts.resize( 1000 );
	if( fonts.empty() )
		fonts.push_back( L"Arial" );
	return fonts;
}

// ---- stato OpenGL: il contesto appartiene a Resolume, lo lasciamo come l'abbiamo trovato ------------
struct GLStateGuard
{
	GLint     program = 0, vao = 0, activeTexture = 0, texture0 = 0, sampler0 = 0, unpackAlign = 4;
	GLboolean blend = GL_FALSE, depth = GL_FALSE, cull = GL_FALSE;

	GLStateGuard()
	{
		glGetIntegerv( GL_CURRENT_PROGRAM, &program );
		glGetIntegerv( GL_VERTEX_ARRAY_BINDING, &vao );
		glGetIntegerv( GL_ACTIVE_TEXTURE, &activeTexture );
		glActiveTexture( GL_TEXTURE0 );
		glGetIntegerv( GL_TEXTURE_BINDING_2D, &texture0 );
		glGetIntegerv( GL_SAMPLER_BINDING, &sampler0 );
		glGetIntegerv( GL_UNPACK_ALIGNMENT, &unpackAlign );
		blend = glIsEnabled( GL_BLEND );
		depth = glIsEnabled( GL_DEPTH_TEST );
		cull  = glIsEnabled( GL_CULL_FACE );
	}

	~GLStateGuard()
	{
		glActiveTexture( GL_TEXTURE0 );
		glBindSampler( 0, (GLuint)sampler0 );
		glBindTexture( GL_TEXTURE_2D, (GLuint)texture0 );
		glActiveTexture( (GLenum)activeTexture );
		glBindVertexArray( (GLuint)vao );
		glUseProgram( (GLuint)program );
		glPixelStorei( GL_UNPACK_ALIGNMENT, unpackAlign );
		if( blend ) glEnable( GL_BLEND ); else glDisable( GL_BLEND );
		if( depth ) glEnable( GL_DEPTH_TEST ); else glDisable( GL_DEPTH_TEST );
		if( cull ) glEnable( GL_CULL_FACE ); else glDisable( GL_CULL_FACE );
	}
};

const char* kVertexShader = R"(#version 410 core
out vec2 uv;
void main()
{
	// un triangolo che copre tutto lo schermo, generato da gl_VertexID (nessun buffer)
	vec2 p = vec2( float( ( gl_VertexID << 1 ) & 2 ), float( gl_VertexID & 2 ) );
	uv = p;
	gl_Position = vec4( p * 2.0 - 1.0, 0.0, 1.0 );
}
)";

const char* kFragmentShader = R"(#version 410 core
in vec2 uv;
out vec4 fragColor;
uniform sampler2D mask;
uniform vec3 bgColor;
uniform vec3 textColor;
uniform float textOn;
void main()
{
	// la maschera e' scritta dall'alto verso il basso: ribalta la coordinata verticale
	float a = texture( mask, vec2( uv.x, 1.0 - uv.y ) ).r * textOn;
	fragColor = vec4( mix( bgColor, textColor, a ), 1.0 );
}
)";

GLuint compileShader( GLenum type, const char* src )
{
	GLuint s = glCreateShader( type );
	glShaderSource( s, 1, &src, nullptr );
	glCompileShader( s );
	GLint ok = 0;
	glGetShaderiv( s, GL_COMPILE_STATUS, &ok );
	if( !ok )
	{
		glDeleteShader( s );
		return 0;
	}
	return s;
}

}// namespace

// =================================================================================================

class CountdownPlugin : public CFFGLPlugin
{
public:
	CountdownPlugin();
	~CountdownPlugin();

	FFResult InitGL( const FFGLViewportStruct* vp ) override;
	FFResult ProcessOpenGL( ProcessOpenGLStruct* pGL ) override;
	FFResult DeInitGL() override;

	FFResult SetFloatParameter( unsigned int index, float value ) override;
	float    GetFloatParameter( unsigned int index ) override;
	FFResult SetTextParameter( unsigned int index, const char* value ) override;
	char*    GetTextParameter( unsigned int index ) override;

private:
	// parametri scritti dal thread dell'host, letti dal thread GL
	struct Params
	{
		int         fontIndex = 0;
		std::string fontFile;
		std::string durationText = "00:10:00";
		long        durationSec  = 600;
		float       bg[ 3 ]      = { 0.0f, 0.0f, 0.0f };
		int         blinkMode    = cdt::BLINK_OFF;
		float       blink[ 3 ]   = { 1.0f, 0.0f, 0.0f };
		std::string thresholdText = "00:01:00";
		long        thresholdSec  = 60;
		bool        restart       = false;
		float       restartPrev   = 0.0f;
	};

	void resolveFont( const Params& p, std::wstring& face, int& weight, bool& italic );
	void loadFontFile( const std::string& path );
	void unloadFontFile();
	void releaseGL();

	std::mutex  mutex_;
	Params      params_;

	std::vector< std::wstring > fontsWide_;
	std::vector< std::string >  fontsUtf8_;

	// font da file
	std::string  fontFileRequested_;
	std::wstring fontFileRegistered_; // percorso registrato con AddFontResourceEx (vuoto = nessuno)
	bool         fontFileOk_ = false;
	std::wstring fontFileFace_;
	int          fontFileWeight_ = 400;
	bool         fontFileItalic_ = false;

	// risorse GL
	GLuint program_ = 0, vao_ = 0, texture_ = 0;
	GLint  uMask_ = -1, uBg_ = -1, uText_ = -1, uTextOn_ = -1;
	int    texW_ = 0, texH_ = 0;

	// rasterizzazione
	TextRasterizer         raster_;
	std::vector< uint8_t > mask_;
	std::wstring           cfgFace_;
	int                    cfgWeight_ = 0, cfgW_ = 0, cfgH_ = 0;
	bool                   cfgItalic_ = false, cfgValid_ = false;
	std::string            lastText_;
	bool                   textureDirty_ = true;

	// tempo
	bool                                  started_ = false;
	std::chrono::steady_clock::time_point start_;
};

static CFFGLPluginInfo PluginInfo(
	PluginFactory< CountdownPlugin >,                       // Create method
	"PCDT",                                                 // Plugin unique ID (4 caratteri)
	"Countdown Timer",                                      // Plugin name
	2,                                                      // API major version number
	1,                                                      // API minor version number
	1,                                                      // Plugin major version number
	0,                                                      // Plugin minor version number
	FF_SOURCE,                                              // Plugin type
	"Countdown timer HH:MM:SS con lampeggio di fine corsa", // Plugin description
	"Countdown Timer FFGL source"                           // About
);

CountdownPlugin::CountdownPlugin() : CFFGLPlugin( false )
{
	SetMinInputs( 0 );
	SetMaxInputs( 0 );

	// Font installati: elenco fissato all'istanza
	fontsWide_ = listInstalledFonts();
	int defaultFont = 0;
	for( size_t i = 0; i < fontsWide_.size(); ++i )
	{
		fontsUtf8_.push_back( narrow( fontsWide_[ i ] ) );
		if( lstrcmpiW( fontsWide_[ i ].c_str(), L"Arial" ) == 0 )
			defaultFont = (int)i;
	}
	params_.fontIndex = defaultFont;

	SetOptionParamInfo( P_FONT, "Font", (unsigned int)fontsUtf8_.size(), (float)defaultFont );
	for( unsigned int i = 0; i < fontsUtf8_.size(); ++i )
		SetParamElementInfo( P_FONT, i, fontsUtf8_[ i ].c_str(), (float)i );

	SetParamInfo( P_FONT_FILE, "Font File", FF_TYPE_TEXT, "" );
	SetParamInfo( P_DURATION, "Duration", FF_TYPE_TEXT, "00:10:00" );

	SetParamInfo( P_BG_R, "Background Color", FF_TYPE_RED, 0.0f );
	SetParamInfo( P_BG_G, "BG Green", FF_TYPE_GREEN, 0.0f );
	SetParamInfo( P_BG_B, "BG Blue", FF_TYPE_BLUE, 0.0f );

	SetOptionParamInfo( P_BLINK_MODE, "Blink Mode", 4, 0.0f );
	SetParamElementInfo( P_BLINK_MODE, 0, "OFF", 0.0f );
	SetParamElementInfo( P_BLINK_MODE, 1, "BACKGROUND", 1.0f );
	SetParamElementInfo( P_BLINK_MODE, 2, "TIMER", 2.0f );
	SetParamElementInfo( P_BLINK_MODE, 3, "BOTH", 3.0f );

	SetParamInfo( P_BLINK_R, "Blink Color", FF_TYPE_RED, 1.0f );
	SetParamInfo( P_BLINK_G, "Blink Green", FF_TYPE_GREEN, 0.0f );
	SetParamInfo( P_BLINK_B, "Blink Blue", FF_TYPE_BLUE, 0.0f );

	SetParamInfo( P_THRESHOLD, "Blink Threshold", FF_TYPE_TEXT, "00:01:00" );

	SetParamInfo( P_RESTART, "Restart", FF_TYPE_EVENT, 0.0f );
}

CountdownPlugin::~CountdownPlugin()
{
	unloadFontFile();
}

FFResult CountdownPlugin::InitGL( const FFGLViewportStruct* vp )
{
	glewExperimental = GL_TRUE;
	if( glewInit() != GLEW_OK )
		return FF_FAIL;
	glGetError(); // glewInit puo' lasciare un GL_INVALID_ENUM nei core profile: non e' un errore nostro

	GLuint vs = compileShader( GL_VERTEX_SHADER, kVertexShader );
	GLuint fs = compileShader( GL_FRAGMENT_SHADER, kFragmentShader );
	if( !vs || !fs )
	{
		if( vs ) glDeleteShader( vs );
		if( fs ) glDeleteShader( fs );
		return FF_FAIL;
	}
	program_ = glCreateProgram();
	glAttachShader( program_, vs );
	glAttachShader( program_, fs );
	glLinkProgram( program_ );
	glDeleteShader( vs );
	glDeleteShader( fs );
	GLint linked = 0;
	glGetProgramiv( program_, GL_LINK_STATUS, &linked );
	if( !linked )
	{
		glDeleteProgram( program_ );
		program_ = 0;
		return FF_FAIL;
	}
	uMask_   = glGetUniformLocation( program_, "mask" );
	uBg_     = glGetUniformLocation( program_, "bgColor" );
	uText_   = glGetUniformLocation( program_, "textColor" );
	uTextOn_ = glGetUniformLocation( program_, "textOn" );

	glGenVertexArrays( 1, &vao_ );
	glGenTextures( 1, &texture_ );
	texW_ = texH_ = 0;
	textureDirty_ = true;
	cfgValid_     = false;

	return CFFGLPlugin::InitGL( vp );
}

FFResult CountdownPlugin::DeInitGL()
{
	releaseGL();
	return FF_SUCCESS;
}

void CountdownPlugin::releaseGL()
{
	if( texture_ ) { glDeleteTextures( 1, &texture_ ); texture_ = 0; }
	if( vao_ ) { glDeleteVertexArrays( 1, &vao_ ); vao_ = 0; }
	if( program_ ) { glDeleteProgram( program_ ); program_ = 0; }
	texW_ = texH_ = 0;
}

// ---- parametri ----------------------------------------------------------------------------------
FFResult CountdownPlugin::SetFloatParameter( unsigned int index, float value )
{
	std::lock_guard< std::mutex > lock( mutex_ );
	switch( index )
	{
	case P_FONT:
		params_.fontIndex = (int)( value + 0.5f );
		break;
	case P_BG_R: params_.bg[ 0 ] = value; break;
	case P_BG_G: params_.bg[ 1 ] = value; break;
	case P_BG_B: params_.bg[ 2 ] = value; break;
	case P_BLINK_MODE:
		params_.blinkMode = std::max( 0, std::min( 3, (int)( value + 0.5f ) ) );
		break;
	case P_BLINK_R: params_.blink[ 0 ] = value; break;
	case P_BLINK_G: params_.blink[ 1 ] = value; break;
	case P_BLINK_B: params_.blink[ 2 ] = value; break;
	case P_RESTART:
		if( value >= 0.5f && params_.restartPrev < 0.5f )
			params_.restart = true; // fronte di salita = pressione del pulsante
		params_.restartPrev = value;
		break;
	default:
		return FF_FAIL;
	}
	return FF_SUCCESS;
}

float CountdownPlugin::GetFloatParameter( unsigned int index )
{
	std::lock_guard< std::mutex > lock( mutex_ );
	switch( index )
	{
	case P_FONT: return (float)params_.fontIndex;
	case P_BG_R: return params_.bg[ 0 ];
	case P_BG_G: return params_.bg[ 1 ];
	case P_BG_B: return params_.bg[ 2 ];
	case P_BLINK_MODE: return (float)params_.blinkMode;
	case P_BLINK_R: return params_.blink[ 0 ];
	case P_BLINK_G: return params_.blink[ 1 ];
	case P_BLINK_B: return params_.blink[ 2 ];
	case P_RESTART: return params_.restartPrev;
	default: return 0.0f;
	}
}

FFResult CountdownPlugin::SetTextParameter( unsigned int index, const char* value )
{
	std::string text = value ? value : "";
	std::lock_guard< std::mutex > lock( mutex_ );
	switch( index )
	{
	case P_FONT_FILE:
		params_.fontFile = text;
		return FF_SUCCESS;
	case P_DURATION:
	{
		params_.durationText = text;
		long s = 0;
		if( cdt::parseTime( text, s ) && s != params_.durationSec )
		{
			params_.durationSec = s;
			params_.restart     = true; // cambiare la durata riporta il countdown al nuovo valore iniziale
		}
		return FF_SUCCESS;
	}
	case P_THRESHOLD:
	{
		params_.thresholdText = text;
		long s = 0;
		if( cdt::parseTime( text, s ) )
			params_.thresholdSec = s;
		return FF_SUCCESS;
	}
	default:
		return FF_FAIL;
	}
}

char* CountdownPlugin::GetTextParameter( unsigned int index )
{
	std::lock_guard< std::mutex > lock( mutex_ );
	switch( index )
	{
	case P_FONT_FILE: return const_cast< char* >( params_.fontFile.c_str() );
	case P_DURATION: return const_cast< char* >( params_.durationText.c_str() );
	case P_THRESHOLD: return const_cast< char* >( params_.thresholdText.c_str() );
	default: return (char*)FF_FAIL;
	}
}

// ---- font da file -------------------------------------------------------------------------------
void CountdownPlugin::unloadFontFile()
{
	if( !fontFileRegistered_.empty() )
	{
		RemoveFontResourceExW( fontFileRegistered_.c_str(), FR_PRIVATE, 0 );
		fontFileRegistered_.clear();
	}
	fontFileOk_ = false;
}

void CountdownPlugin::loadFontFile( const std::string& path )
{
	unloadFontFile();
	fontFileRequested_ = path;
	if( path.empty() )
		return;

	std::wstring wpath = widen( path );
	std::ifstream f( std::filesystem::path( wpath ), std::ios::binary );
	if( !f.good() )
		return;
	std::vector< uint8_t > data( ( std::istreambuf_iterator< char >( f ) ), std::istreambuf_iterator< char >() );

	cdt::FontFileInfo info;
	if( !cdt::parseFontFile( data.data(), data.size(), info ) )
		return;
	if( AddFontResourceExW( wpath.c_str(), FR_PRIVATE, 0 ) == 0 )
		return;

	fontFileRegistered_ = wpath;
	fontFileFace_.assign( info.family.begin(), info.family.end() );
	fontFileWeight_ = info.weight;
	fontFileItalic_ = info.italic;
	fontFileOk_     = true;
}

void CountdownPlugin::resolveFont( const Params& p, std::wstring& face, int& weight, bool& italic )
{
	std::string path = trimPath( p.fontFile );
	if( path != fontFileRequested_ )
		loadFontFile( path );

	if( !path.empty() && fontFileOk_ )
	{
		face   = fontFileFace_;
		weight = fontFileWeight_;
		italic = fontFileItalic_;
		return;
	}
	// file assente o non valido: si usa il font scelto nel menu
	int idx = std::max( 0, std::min( (int)fontsWide_.size() - 1, p.fontIndex ) );
	face    = fontsWide_[ (size_t)idx ];
	weight  = 400;
	italic  = false;
}

// ---- rendering ----------------------------------------------------------------------------------
FFResult CountdownPlugin::ProcessOpenGL( ProcessOpenGLStruct* )
{
	if( !program_ )
		return FF_FAIL;

	Params p;
	{
		std::lock_guard< std::mutex > lock( mutex_ );
		p               = params_;
		params_.restart = false;
	}

	const auto now = std::chrono::steady_clock::now();
	if( !started_ || p.restart )
	{
		start_   = now;
		started_ = true;
	}
	const double elapsed = std::chrono::duration< double >( now - start_ ).count();
	const cdt::Frame frame = cdt::evaluate( elapsed, p.durationSec, p.thresholdSec, p.blinkMode );

	GLint viewport[ 4 ] = { 0, 0, 0, 0 };
	glGetIntegerv( GL_VIEWPORT, viewport );
	const int w = viewport[ 2 ], h = viewport[ 3 ];
	if( w <= 0 || h <= 0 )
		return FF_SUCCESS;

	// font corrente
	std::wstring face;
	int          weight = 400;
	bool         italic = false;
	resolveFont( p, face, weight, italic );

	if( !cfgValid_ || face != cfgFace_ || weight != cfgWeight_ || italic != cfgItalic_ || w != cfgW_ || h != cfgH_ )
	{
		cfgValid_ = raster_.configure( face, weight, italic, w, h );
		if( !cfgValid_ && face != L"Arial" )
			cfgValid_ = raster_.configure( L"Arial", 400, false, w, h ); // ultima rete di sicurezza
		cfgFace_      = face;
		cfgWeight_    = weight;
		cfgItalic_    = italic;
		cfgW_         = w;
		cfgH_         = h;
		textureDirty_ = true;
	}

	const std::string text = cdt::formatHMS( frame.displaySeconds );
	if( text != lastText_ )
	{
		lastText_     = text;
		textureDirty_ = true;
	}

	GLStateGuard guard; // ripristina tutto lo stato toccato qui sotto

	if( textureDirty_ )
	{
		if( cfgValid_ )
			raster_.render( text, mask_ );
		else
			mask_.assign( (size_t)w * (size_t)h, 0 );

		glActiveTexture( GL_TEXTURE0 );
		glBindTexture( GL_TEXTURE_2D, texture_ );
		glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
		if( texW_ != w || texH_ != h )
		{
			glTexImage2D( GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, mask_.data() );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
			texW_ = w;
			texH_ = h;
		}
		else
		{
			glTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, mask_.data() );
		}
		textureDirty_ = false;
	}

	const float* bg = frame.backgroundAlert ? p.blink : p.bg;
	float        fg[ 3 ];
	cdt::contrastColor( bg, fg );

	glUseProgram( program_ );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, texture_ );
	glBindSampler( 0, 0 );
	glUniform1i( uMask_, 0 );
	glUniform3f( uBg_, bg[ 0 ], bg[ 1 ], bg[ 2 ] );
	glUniform3f( uText_, fg[ 0 ], fg[ 1 ], fg[ 2 ] );
	glUniform1f( uTextOn_, frame.digitsVisible ? 1.0f : 0.0f );

	glDisable( GL_BLEND );
	glDisable( GL_DEPTH_TEST );
	glDisable( GL_CULL_FACE );

	glBindVertexArray( vao_ );
	glDrawArrays( GL_TRIANGLES, 0, 3 );

	return FF_SUCCESS;
}
