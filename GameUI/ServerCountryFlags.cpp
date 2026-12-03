#include "ServerCountryFlags.h"
#include "ServerCountryFlagsResource.h"

#include "Image.h"
#include "ImageList.h"
#include "vgui/VGuiVertex.h"
#include "vgui_controls/Controls.h"

#include <windows.h>
#include <cstring>

namespace
{
constexpr int kRangeBytes = 10; // IPv4 start, IPv4 end, and two ASCII letters.
constexpr int kTextureSize = 16;
constexpr int kFlagHeight = 11;
constexpr int kFlagBytes = 2 + kTextureSize * kTextureSize * 4;

int FlagHeight( int width )
{
	return ( width * kFlagHeight + kTextureSize / 2 ) / kTextureSize;
}

const unsigned char* LoadAsset( int id, DWORD& size )
{
	static int moduleAnchor;
	HMODULE module = nullptr;
	if ( !GetModuleHandleExA( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		reinterpret_cast<LPCSTR>( &moduleAnchor ), &module ) )
		return nullptr;
	HRSRC resource = FindResourceA( module, MAKEINTRESOURCEA( id ), RT_RCDATA );
	if ( !resource )
		return nullptr;
	HGLOBAL data = LoadResource( module, resource );
	if ( !data )
		return nullptr;
	size = SizeofResource( module, resource );
	return static_cast<const unsigned char*>( LockResource( data ) );
}

unsigned CountryIndex( const unsigned char* code )
{
	if ( code[0] < 'A' || code[0] > 'Z' || code[1] < 'A' || code[1] > 'Z' )
		return 26 * 26;
	return ( code[0] - 'A' ) * 26 + code[1] - 'A';
}

class CFlagImage : public vgui2::Image
{
public:
	CFlagImage( const unsigned char* pixels, int width )
	{
		m_texture = vgui2::surface()->CreateNewTextureID( true );
		vgui2::surface()->DrawSetTextureRGBA( m_texture, pixels, kTextureSize, kTextureSize, 0, false );
		SetSize( width, FlagHeight( width ) );
	}

	~CFlagImage() override
	{
		vgui2::surface()->DeleteTextureByID( m_texture );
	}

	void Paint() override
	{
		int x, y, wide, tall;
		GetPos( x, y );
		GetSize( wide, tall );
		constexpr float bottom = static_cast<float>( kFlagHeight ) / kTextureSize;
		vgui2::VGuiVertex vertices[] = {
			{ x, y, 0.0f, 0.0f }, { x + wide, y, 1.0f, 0.0f },
			{ x + wide, y + tall, 1.0f, bottom }, { x, y + tall, 0.0f, bottom }
		};
		DrawSetColor( 255, 255, 255, 255 );
		DrawSetTexture( m_texture );
		vgui2::surface()->DrawTexturedPolygon( vertices, 4 );
	}

private:
	int m_texture;
};

class CUnknownFlagImage : public vgui2::Image
{
public:
	explicit CUnknownFlagImage( int width ) { SetSize( width, FlagHeight( width ) ); }

	void Paint() override
	{
		int x, y, wide, tall;
		GetPos( x, y );
		GetSize( wide, tall );
		DrawSetColor( 159, 173, 150, 255 );
		vgui2::surface()->DrawFilledRect( x + wide / 3, y + tall / 2, x + wide * 2 / 3, y + tall / 2 + 1 );
	}
};
}

CServerCountryFlags::CServerCountryFlags( vgui2::ImageList& images, int width ) : m_images( images ), m_width( width )
{
	m_unknownImage = std::make_unique<CUnknownFlagImage>( m_width );
	m_unknownIndex = m_images.AddImage( m_unknownImage.get() );

	DWORD size = 0;
	m_ranges = LoadAsset( GAMEUI_SERVER_COUNTRY_RANGES, size );
	if ( m_ranges && size % kRangeBytes == 0 )
		m_rangeCount = size / kRangeBytes;

	const unsigned char* flags = LoadAsset( GAMEUI_SERVER_COUNTRY_FLAGS, size );
	for ( DWORD offset = 0; flags && offset + kFlagBytes <= size; offset += kFlagBytes )
	{
		const unsigned index = CountryIndex( flags + offset );
		if ( index < m_flags.size() )
			m_flags[index].pixels = flags + offset + 2;
	}
}

CServerCountryFlags::~CServerCountryFlags() = default;

int CServerCountryFlags::GetImageIndex( std::uint32_t ip, char ( &country )[3] )
{
	country[0] = '\0';
	country[2] = '\0';
	unsigned first = 0;
	unsigned last = m_rangeCount;
	while ( first < last )
	{
		const unsigned middle = first + ( last - first ) / 2;
		const unsigned char* entry = m_ranges + middle * kRangeBytes;
		std::uint32_t start, end;
		std::memcpy( &start, entry, sizeof( start ) );
		std::memcpy( &end, entry + sizeof( start ), sizeof( end ) );
		if ( ip < start )
			last = middle;
		else if ( ip > end )
			first = middle + 1;
		else
		{
			country[0] = static_cast<char>( entry[8] );
			country[1] = static_cast<char>( entry[9] );
			const unsigned index = CountryIndex( entry + 8 );
			if ( index >= m_flags.size() || !m_flags[index].pixels )
				break;
			Flag& flag = m_flags[index];
			if ( !flag.image )
			{
				flag.image = std::make_unique<CFlagImage>( flag.pixels, m_width );
				flag.index = m_images.AddImage( flag.image.get() );
			}
			return flag.index;
		}
	}
	return m_unknownIndex;
}
