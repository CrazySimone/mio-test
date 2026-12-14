// TextRasterizerWin.h - rasterizza "HH:MM:SS" con GDI in una maschera 8 bit (copertura 0-255).
// Le cifre sono disposte in celle a larghezza fissa: il testo non "balla" quando cambiano i numeri.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

class TextRasterizer
{
public:
	TextRasterizer();
	~TextRasterizer();
	TextRasterizer( const TextRasterizer& )            = delete;
	TextRasterizer& operator=( const TextRasterizer& ) = delete;

	// Prepara font e layout per una superficie width x height (testo centrato, ~90% della larghezza).
	bool configure( const std::wstring& faceName, int weight, bool italic, int width, int height );

	// Disegna il testo (ASCII: cifre e ':') nella maschera width*height, riga 0 = alto.
	void render( const std::string& text, std::vector< uint8_t >& mask );

private:
	struct Impl;
	Impl* impl_;
};
