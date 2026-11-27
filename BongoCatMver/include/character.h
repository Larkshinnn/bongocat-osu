#pragma once

#include <string>
#include <vector>
#include <SFML/Graphics.hpp>

// Character packs for keyboard mode (mode 2).
//
// A pack is a folder characters/<name>/ holding idle.png (no key down) and
// type_0.png, type_1.png, ... (typing frames). Every key press switches to a
// random typing frame; with no key held the idle frame shows. The character is
// fitted into the window below the bubble area; config "transform" then moves,
// scales, rotates and flips it (see view()). The speech bubble is drawn with
// the default view, so it never moves with the character.
namespace character
{
	bool load(const std::string& name);   // false (and inactive) when the pack is missing
	void unload();
	bool active();
	void draw();                          // poll keys, draw the current frame
	sf::Vector2f pivot();                 // centre of the character, the rotate / flip pivot

	// The view that applies config "transform" around `pivot` (window coordinates).
	sf::View view(sf::Vector2f pivot);

	std::vector<std::string> list();      // pack names under characters/

	// Build characters/<name>/ from image files (PNG, JPG, BMP, GIF; every GIF frame counts).
	// `idle` may be empty (the first typing frame is used). Frames are aligned bottom-centre
	// and cropped to their combined visible area. Returns false with `err` set on failure.
	bool import_pack(const std::string& name, const std::wstring& idle,
		const std::vector<std::wstring>& frames, std::wstring& err, int& frame_count);
}
