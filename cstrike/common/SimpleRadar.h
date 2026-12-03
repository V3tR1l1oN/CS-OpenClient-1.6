#pragma once

#include <algorithm>
#include <cmath>
#include <array>
#include <vector>

namespace SimpleRadar
{
inline constexpr int Size = 140;
inline constexpr int Opacity = 175;
inline constexpr int Range = 2048;

struct Rgb
{
	int r, g, b;
	constexpr int Packed() const { return ( r << 16 ) | ( g << 8 ) | b; }
};
inline constexpr Rgb Background{ 18, 26, 29 }, Outline{ 113, 134, 126 }, Cone{ 130, 190, 224 };
inline constexpr Rgb Terrorist{ 247, 156, 78 }, CounterTerrorist{ 100, 200, 247 }, Enemy{ 255, 88, 92 }, Self{ 247, 248, 238 };
inline constexpr int ConeOpacity = 48;
inline constexpr int DefaultScale = 100;

inline int ScaleMarker( int base, int percent )
{
	return (std::max)( 2, ( base * (std::clamp)( percent, 60, 160 ) + 50 ) / 100 );
}

inline Rgb ColorFromValue( float value )
{
	const int color = static_cast<int>( (std::clamp)( value, 0.0f, 16777215.0f ) );
	return { ( color >> 16 ) & 255, ( color >> 8 ) & 255, color & 255 };
}

inline int Radius( int screenHeight, int size )
{
	return (std::clamp)( size, 90, 190 ) * (std::clamp)( screenHeight, 480, 1440 ) / 1440;
}

template <typename Rect>
void DrawDisc( const Rect& rect, int x, int y, int radius, int r, int g, int b, int alpha )
{
	const float outer = radius + 0.5f;
	for ( int row = -radius; row <= radius; ++row )
	{
		const float extent = std::sqrt( outer * outer - row * row );
		const int half = static_cast<int>( extent + 0.5f );
		const int edge = static_cast<int>( alpha * ( extent + 0.5f - half ) );
		if ( half > 0 )
			rect( x - half + 1, y + row, 2 * half - 1, 1, r, g, b, alpha );
		if ( edge > 0 )
		{
			rect( x - half, y + row, 1, 1, r, g, b, edge );
			if ( half > 0 )
				rect( x + half, y + row, 1, 1, r, g, b, edge );
		}
	}
}

struct CircleSpan
{
	int x, y, width;
	int outlineCoverage, fillCoverage;
};

inline const std::vector<CircleSpan>& CircleSpans( int radius )
{
	static int cachedRadius = 0;
	static std::vector<CircleSpan> spans;
	if ( cachedRadius == radius )
		return spans;

	cachedRadius = radius;
	spans.clear();
	constexpr int samples = 8;
	constexpr int levels = 32;
	const float outside = static_cast<float>( radius );
	const float inside = outside - 1.65f;
	for ( int row = -radius; row <= radius; ++row )
	{
		std::array<float, samples> outer{}, inner{};
		float furthest = 0;
		for ( int sample = 0; sample < samples; ++sample )
		{
			const float y = row + ( sample + 0.5f ) / samples - 0.5f;
			const float outerSq = outside * outside - y * y;
			const float innerSq = inside * inside - y * y;
			outer[sample] = outerSq > 0 ? std::sqrt( outerSq ) : -1.0f;
			inner[sample] = innerSq > 0 ? std::sqrt( innerSq ) : -1.0f;
			furthest = (std::max)( furthest, outer[sample] );
		}
		const int extent = static_cast<int>( std::ceil( furthest ) );
		for ( int col = -extent; col <= extent; ++col )
		{
			float outerSum = 0, innerSum = 0;
			const float nearEdge = (std::fabs)( static_cast<float>( col ) ) - 0.5f;
			for ( int sample = 0; sample < samples; ++sample )
			{
				const auto coverage = [nearEdge]( float half )
				{
					if ( half < 0 )
						return 0.0f;
					return (std::clamp)( nearEdge < 0 ? half * 2.0f : half - nearEdge, 0.0f, 1.0f );
				};
				outerSum += coverage( outer[sample] );
				innerSum += coverage( inner[sample] );
			}
			const int total = static_cast<int>( outerSum * levels / samples + 0.5f );
			const int fill = static_cast<int>( innerSum * levels / samples + 0.5f );
			if ( total == 0 )
				continue;
			const int outline = total - fill;
			if ( !spans.empty() )
			{
				auto& previous = spans.back();
				if ( previous.y == row && previous.x + previous.width == col &&
					previous.outlineCoverage == outline && previous.fillCoverage == fill )
				{
					++previous.width;
					continue;
				}
			}
			spans.push_back( { col, row, 1, outline, fill } );
		}
	}
	return spans;
}

template <typename Rect>
void DrawBackground( const Rect& rect, int x, int y, int radius, int opacity,
	Rgb background = Background, Rgb outline = Outline, Rgb cone = Cone, int coneOpacity = 0, float fov = 90.0f )
{
	for ( const auto& span : CircleSpans( radius ) )
	{
		const int border = span.outlineCoverage, fill = span.fillCoverage;
		const int total = border + fill;
		rect( x + span.x, y + span.y, span.width, 1,
			( outline.r * border + background.r * fill ) / total,
			( outline.g * border + background.g * fill ) / total,
			( outline.b * border + background.b * fill ) / total, ( opacity * total + 16 ) / 32 );
	}
	if ( coneOpacity <= 0 )
		return;
	const int inner = radius - 3;
	const float slope = std::tan( (std::clamp)( fov, 10.0f, 160.0f ) * 0.008726646f );
	for ( int row = 1; row <= inner; ++row )
	{
		const int half = static_cast<int>( (std::min)( row * slope, std::sqrt( float( inner * inner - row * row ) ) ) );
		rect( x - half, y - row, 2 * half + 1, 1, cone.r, cone.g, cone.b, coneOpacity );
	}
}

template <typename Rect>
void DrawMarker( const Rect& rect, int x, int y, int size, int r, int g, int b )
{
	DrawDisc( rect, x, y, size + 1, 10, 15, 18, 245 );
	DrawDisc( rect, x, y, size, r, g, b, 255 );
	if ( size >= 3 )
		rect( x - 1, y - 1, 2, 1, 255, 255, 255, 105 );
}

template <typename Rect>
void DrawEdgeArrow( const Rect& rect, int x, int y, int size, float nx, float ny, Rgb color )
{
	for ( int dy = -size; dy <= size; ++dy )
	{
		for ( int dx = -size; dx <= size; ++dx )
		{
			const float forward = dx * nx + dy * ny;
			const float side = (std::fabs)( dx * ny - dy * nx );
			const float edge = size - forward - 1.6f * side;
			if ( forward < -size * 0.55f || edge < -0.5f )
				continue;
			const int alpha = static_cast<int>( (std::min)( 1.0f, edge + 0.5f ) * 255 );
			rect( x + dx, y + dy, 1, 1, color.r, color.g, color.b, alpha );
		}
	}
}

template <typename Rect>
void DrawLocalPlayer( const Rect& rect, int x, int y, int size, Rgb color = Self )
{
	for ( int row = 0; row <= 2 * size; ++row )
	{
		const int half = row / 2;
		const int notch = (std::max)( 0, row - size - 1 );
		const int yy = y - size + row;
		rect( x - half - 1, yy, 2 * half + 3, 1, 10, 15, 18, 235 );
		if ( notch == 0 )
			rect( x - half, yy, 2 * half + 1, 1, color.r, color.g, color.b, 255 );
		else
		{
			rect( x - half, yy, half - notch + 1, 1, color.r, color.g, color.b, 255 );
			rect( x + notch, yy, half - notch + 1, 1, color.r, color.g, color.b, 255 );
		}
	}
}
}
