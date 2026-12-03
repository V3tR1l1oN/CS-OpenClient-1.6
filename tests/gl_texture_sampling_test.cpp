#include "../engine/gl_texture_sampling.h"

#include <array>
#include <cassert>
#include <vector>

int main()
{
	assert( GL_FitsPalettedUpload( 640, 480 ) );
	assert( GL_FitsPalettedUpload( 640 * 480, 1 ) );
	assert( !GL_FitsPalettedUpload( 641, 480 ) );
	assert( !GL_FitsPalettedUpload( 640 * 480 + 1, 1 ) );
	assert( !GL_FitsPalettedUpload( 1, 0 ) );
	assert( !GL_FitsPalettedUpload( -1, 1 ) );

	// Four RGBA pixels become one average; bytes beyond the source stay intact.
	std::array<unsigned char, 17> rgba = {
		0, 10, 20, 30, 40, 50, 60, 70,
		80, 90, 100, 110, 120, 130, 140, 150, 0xA5
	};
	GL_MipMap( rgba.data(), 2, 2, 4 );
	assert( rgba[0] == 60 && rgba[1] == 70 && rgba[2] == 80 && rgba[3] == 90 );
	assert( rgba[16] == 0xA5 );

	std::array<unsigned char, 5> column = { 10, 30, 50, 70, 0xA5 };
	GL_MipMap( column.data(), 1, 4, 1 );
	assert( column[0] == 20 && column[1] == 60 );
	GL_MipMap( column.data(), 1, 2, 1 );
	assert( column[0] == 40 && column[4] == 0xA5 );

	std::array<unsigned char, 5> row = { 10, 30, 50, 70, 0xA5 };
	GL_MipMap( row.data(), 4, 1, 1 );
	assert( row[0] == 20 && row[1] == 60 && row[4] == 0xA5 );

	std::array<unsigned char, 10> odd = { 10, 30, 0, 50, 70, 0, 0, 0, 0, 0xA5 };
	GL_MipMap( odd.data(), 3, 3, 1 );
	assert( odd[0] == 40 && odd[9] == 0xA5 );

	unsigned char pixels[] = { 10, 20, 30, 40 };
	std::array<unsigned char, 4> output = { 0, 0xA5, 0xA5, 0xA5 };
	GL_ResampleAlphaTexture( pixels, 2, 2, output.data(), 1, 1 );
	assert( output[0] == 25 );
	assert( output[1] == 0xA5 && output[2] == 0xA5 && output[3] == 0xA5 );

	// A 1024-pixel source exposes the old 8-bit horizontal-index truncation.
	std::vector<unsigned char> wide( 1024, 0 );
	for ( int i = 512; i < 1024; ++i )
		wide[i] = 200;
	output = { 0, 0xA5, 0xA5, 0xA5 };
	GL_ResampleAlphaTexture( wide.data(), 1024, 1, output.data(), 1, 1 );
	assert( output[0] == 100 && output[1] == 0xA5 );

	// The old fixed-size sample-index arrays had room for only 1024 outputs.
	std::vector<unsigned char> many( 2048, 13 ), resampled( 1026, 0xA5 );
	GL_ResampleAlphaTexture( many.data(), 2048, 1, resampled.data(), 1025, 1 );
	for ( int i = 0; i < 1025; ++i )
		assert( resampled[i] == 13 );
	assert( resampled[1025] == 0xA5 );
}
