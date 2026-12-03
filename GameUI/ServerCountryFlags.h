#pragma once

#include <array>
#include <cstdint>
#include <memory>

namespace vgui2 { class Image; class ImageList; }

class CServerCountryFlags
{
public:
	CServerCountryFlags( vgui2::ImageList& images, int width );
	~CServerCountryFlags();
	int GetImageIndex( std::uint32_t ip, char ( &country )[3] );
	int GetUnknownImageIndex() const { return m_unknownIndex; }

private:
	struct Flag
	{
		const unsigned char* pixels = nullptr;
		std::unique_ptr<vgui2::Image> image;
		int index = 0;
	};

	vgui2::ImageList& m_images;
	int m_width;
	const unsigned char* m_ranges = nullptr;
	unsigned int m_rangeCount = 0;
	std::unique_ptr<vgui2::Image> m_unknownImage;
	int m_unknownIndex = 0;
	std::array<Flag, 26 * 26> m_flags;
};
