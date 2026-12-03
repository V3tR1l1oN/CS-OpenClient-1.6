#ifndef ENGINE_GL_TEXTURE_SAMPLING_H
#define ENGINE_GL_TEXTURE_SAMPLING_H

#include <cstddef>
#include <cstdint>
#include <vector>

inline bool GL_FitsPalettedUpload( int width, int height )
{
	return width > 0 && height > 0 &&
		(size_t)width <= ( 640u * 480u ) / (size_t)height;
}

// Reduce a 1- or 4-channel image in place. A mip of a 1-pixel-wide or
// 1-pixel-tall image still needs to average the other dimension.
inline void GL_MipMap( unsigned char* image, int width, int height, int channels )
{
	if ( !image || width <= 0 || height <= 0 || ( channels != 1 && channels != 4 ) )
		return;

	const int outWidth = width > 1 ? width / 2 : 1;
	const int outHeight = height > 1 ? height / 2 : 1;
	for ( int y = 0; y < outHeight; ++y )
	{
		const int y0 = y * 2;
		const int y1 = height > 1 ? y0 + 1 : y0;
		for ( int x = 0; x < outWidth; ++x )
		{
			const int x0 = x * 2;
			const int x1 = width > 1 ? x0 + 1 : x0;
			for ( int channel = 0; channel < channels; ++channel )
			{
				const int sum = image[( y0 * width + x0 ) * channels + channel] +
					image[( y0 * width + x1 ) * channels + channel] +
					image[( y1 * width + x0 ) * channels + channel] +
					image[( y1 * width + x1 ) * channels + channel];
				image[( y * outWidth + x ) * channels + channel] = (unsigned char)( sum / 4 );
			}
		}
	}
}

inline void GL_ResampleAlphaTexture( unsigned char* in, int inwidth, int inheight,
	unsigned char* out, int outwidth, int outheight )
{
	if ( !in || !out || inwidth <= 0 || inheight <= 0 || outwidth <= 0 || outheight <= 0 )
		return;

	std::vector<unsigned int> p1( outwidth ), p2( outwidth );
	const std::uint64_t fracstep = ( (std::uint64_t)inwidth << 16 ) / outwidth;
	std::uint64_t frac = fracstep >> 2;
	for ( int i = 0; i < outwidth; ++i )
	{
		p1[i] = (unsigned int)( frac >> 16 );
		frac += fracstep;
	}
	frac = 3 * ( fracstep >> 2 );
	for ( int i = 0; i < outwidth; ++i )
	{
		p2[i] = (unsigned int)( frac >> 16 );
		frac += fracstep;
	}

	for ( int i = 0; i < outheight; ++i, out += outwidth )
	{
		const unsigned char* inrow = in + inwidth * (int)( ( i + 0.25 ) * inheight / outheight );
		const unsigned char* inrow2 = in + inwidth * (int)( ( i + 0.75 ) * inheight / outheight );
		for ( int j = 0; j < outwidth; ++j )
			out[j] = ( inrow[p1[j]] + inrow[p2[j]] + inrow2[p1[j]] + inrow2[p2[j]] ) >> 2;
	}
}

#endif // ENGINE_GL_TEXTURE_SAMPLING_H
