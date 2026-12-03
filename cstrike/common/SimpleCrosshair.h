#pragma once

#include "SimpleRadar.h"
#include <initializer_list>

namespace SimpleCrosshair
{
enum Setting
{
	Shape, Length, Gap, Thickness, Horizontal, Vertical, Dot, Ring, Opacity,
	Outline, OutlineOpacity, Spread, Count
};

inline constexpr int StepsPerUnit = 10;

struct SettingInfo
{
	const char* cvar;
	const char* label;
	int minimum, maximum, initial;
};

inline constexpr SettingInfo Settings[Count] = {
	{ "cl_crosshair_shape", "#CS16_CrosshairShape", 0, 5, 0 },
	{ "cl_crosshair_length", "#CS16_CrosshairLength", 20, 250, 100 },
	{ "cl_crosshair_gap", "#CS16_CrosshairGap", -12, 35, 0 },
	{ "cl_crosshair_thickness", "#CS16_CrosshairThickness", 1, 10, 1 },
	{ "cl_crosshair_horizontal", "#CS16_CrosshairHorizontal", 0, 200, 100 },
	{ "cl_crosshair_vertical", "#CS16_CrosshairVertical", 0, 200, 100 },
	{ "cl_crosshair_dot", "#CS16_CrosshairDot", 0, 16, 0 },
	{ "cl_crosshair_ring", "#CS16_CrosshairRing", 4, 30, 10 },
	{ "cl_crosshair_opacity", "#CS16_CrosshairOpacity", 10, 100, 100 },
	{ "cl_crosshair_outline", "#CS16_CrosshairOutline", 0, 5, 0 },
	{ "cl_crosshair_outline_opacity", "#CS16_CrosshairOutlineOpacity", 0, 100, 100 },
	{ "cl_crosshair_spread", "#CS16_CrosshairSpread", 0, 200, 100 },
};

struct Style
{
	float values[Count]{};
	SimpleRadar::Rgb outlineColor{};
};

inline int ScaleBase( int preset, int width )
{
	const int bases[] = { width <= 640 ? 1024 : width < 1024 ? 800 : 640, 1024, 800, 640 };
	return bases[(std::clamp)( preset, 0, 3 )];
}

// Each primitive contributes to one coverage mask, so intersecting arms and
// outlines never accumulate extra opacity at their joins.
struct Primitive
{
	float x = 0.0f, y = 0.0f;
	float halfWidth = 0.0f, halfHeight = 0.0f;
	float cosine = 1.0f, sine = 0.0f;
	float ringRadius = 0.0f;

	float Distance( float px, float py ) const
	{
		const float dx = px - x, dy = py - y;
		if ( ringRadius > 0.0f )
			return std::fabs( std::sqrt( dx * dx + dy * dy ) - ringRadius ) - halfWidth;
		const float along = std::fabs( dx * cosine + dy * sine ) - halfWidth;
		const float across = std::fabs( dy * cosine - dx * sine ) - halfHeight;
		if ( along <= 0.0f || across <= 0.0f )
			return (std::max)( along, across );
		return std::sqrt( along * along + across * across );
	}

	float ExtentX() const { return ringRadius + halfWidth * std::fabs( cosine ) + halfHeight * std::fabs( sine ); }
	float ExtentY() const { return ringRadius + halfWidth * std::fabs( sine ) + halfHeight * std::fabs( cosine ); }
};

template<class Fill>
void Draw( const Fill& fill, int x, int y, float scale, float baseGap, float gap,
	int length, int alpha, SimpleRadar::Rgb color, const Style& style )
{
	const float* value = style.values;
	const int shape = static_cast<int>( value[Shape] );
	const float response = value[Spread] / 100.0f;
	const float distance = (std::max)( 0.0f, ( baseGap + ( gap - baseGap ) * response + value[Gap] ) * scale );
	const float arm = (std::max)( 0.5f, ( 5.0f + ( length - 5 ) * response ) * scale * value[Length] / 100.0f );
	const float horizontal = arm * value[Horizontal] / 100.0f;
	const float vertical = arm * value[Vertical] / 100.0f;
	const float thickness = 1.0f + ( value[Thickness] - 1.0f ) * scale;
	const float stroke = value[Outline] * scale;
	const float dot = value[Dot] * scale;
	const float opacity = alpha * value[Opacity] / 100.0f;
	const float outlineOpacity = opacity * value[OutlineOpacity] / 100.0f;
	Primitive shapes[8];
	int count = 0;
	const auto rect = [&]( float cx, float cy, float wide, float tall )
	{
		if ( wide > 0.0f && tall > 0.0f )
			shapes[count++] = { cx, cy, wide / 2.0f, tall / 2.0f };
	};

	if ( shape == 4 )
	{
		const float radius = (std::max)( 1.0f, value[Ring] * scale );
		shapes[count++] = { 0, 0, thickness / 2.0f, thickness / 2.0f, 1, 0, radius };
	}
	else if ( shape == 2 )
	{
		const float diagonal = std::sqrt( horizontal * horizontal + vertical * vertical );
		if ( diagonal > 0.0f )
		{
			for ( int sy : { -1, 1 } )
			{
				for ( int sx : { -1, 1 } )
					shapes[count++] = { sx * ( distance + horizontal / 2.0f ), sy * ( distance + vertical / 2.0f ),
						diagonal / 2.0f, thickness / 2.0f, sx * horizontal / diagonal, sy * vertical / diagonal };
			}
		}
	}
	else if ( shape != 3 )
	{
		const float offsetX = distance + horizontal / 2.0f - 0.5f;
		const float offsetY = distance + vertical / 2.0f - 0.5f;
		rect( -offsetX, 0, horizontal, thickness );
		rect( offsetX, 0, horizontal, thickness );
		if ( shape == 5 )
		{
			if ( horizontal > 0.0f )
			{
				const float end = distance + horizontal - thickness / 2.0f - 0.5f;
				rect( -end, 0, thickness, vertical );
				rect( end, 0, thickness, vertical );
			}
		}
		else
		{
			if ( shape != 1 )
				rect( 0, -offsetY, thickness, vertical );
			rect( 0, offsetY, thickness, vertical );
		}
	}
	const float centerSize = shape == 3 && dot == 0.0f ? thickness + 2.0f : dot;
	rect( 0, 0, centerSize, centerSize );

	const float padding = stroke + 0.5f;
	float extentX[8], extentY[8], extent = 0.0f;
	for ( int i = 0; i < count; ++i )
	{
		extentX[i] = shapes[i].ExtentX() + padding;
		extentY[i] = shapes[i].ExtentY() + padding;
		extent = (std::max)( extent, std::fabs( shapes[i].y ) + extentY[i] );
	}
	const int rows = static_cast<int>( std::ceil( extent ) );
	for ( int row = -rows; row <= rows; ++row )
	{
		float left = 0, right = 0;
		int visible[8], visibleCount = 0;
		for ( int i = 0; i < count; ++i )
		{
			if ( std::fabs( row - shapes[i].y ) > extentY[i] )
				continue;
			visible[visibleCount++] = i;
			left = (std::min)( left, shapes[i].x - extentX[i] );
			right = (std::max)( right, shapes[i].x + extentX[i] );
		}
		if ( !visibleCount )
			continue;

		const int first = static_cast<int>( std::floor( left ) );
		const int last = static_cast<int>( std::ceil( right ) );
		int runStart = first, ink = 0, edge = 0;
		for ( int col = first; col <= last + 1; ++col )
		{
			float signedDistance = padding;
			for ( int index = 0; col <= last && index < visibleCount; ++index )
			{
				const int i = visible[index];
				if ( std::fabs( col - shapes[i].x ) <= extentX[i] )
					signedDistance = (std::min)( signedDistance, shapes[i].Distance( static_cast<float>( col ), static_cast<float>( row ) ) );
			}
			const float coverage = (std::clamp)( 0.5f - signedDistance, 0.0f, 1.0f );
			const float outer = (std::clamp)( 0.5f + stroke - signedDistance, 0.0f, 1.0f );
			const int nextInk = static_cast<int>( coverage * opacity + 0.5f );
			const int nextEdge = static_cast<int>( ( outer - coverage ) * outlineOpacity + 0.5f );
			if ( nextInk == ink && nextEdge == edge )
				continue;
			if ( edge )
				fill( x + runStart, y + row, col - runStart, 1, style.outlineColor, edge, true );
			if ( ink )
				fill( x + runStart, y + row, col - runStart, 1, color, ink, false );
			runStart = col;
			ink = nextInk;
			edge = nextEdge;
		}
	}
}
}
