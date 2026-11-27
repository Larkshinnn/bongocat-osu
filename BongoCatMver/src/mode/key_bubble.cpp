// Speech bubble that shows which key was just pressed (keyboard mode).
//
// One bubble, one key: pressing A, then B, then C shows "A", then "B", then
// "C", each popping in as a fresh bubble, even when typed so fast that the
// keys overlap. A " + " combination only shows for keys really held: Ctrl,
// Alt, Shift and Win while they are down ("Ctrl + C", "Shift + A"), other keys
// once held for "hold_ms" ("W + D"). Every key has a visible name ("Space",
// "Tab", "Shift", "Enter", arrows, ...). The bubble stays while a key is held
// and fades out "timeout_ms" after the last key is released.
#include "header.hpp"
#include "key_bubble.h"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace key_bubble
{
	static bool enabled = true;
	static float center_x = 240.f, top_y = 12.f;   // bubble centre x and top edge
	static float tail_x = 240.f, tail_y = 100.f;   // where the tail points
	static unsigned font_size = 30;
	static sf::Int32 timeout_ms = 2500;
	static std::size_t max_chars = 24;             // longer text keeps its end, prefixed with ".."
	static sf::Int32 hold_ms = 200;                // a key down this long counts as held

	static const sf::Color FILL(255, 255, 255), LINE(52, 62, 110), INK(40, 50, 95);
	static const float OUTLINE = 3.f;
	static const sf::Int32 FADE_MS = 400;
	static const sf::Int32 POP_MS = 120;           // grow-in time of a new bubble

	static sf::String text;
	static sf::Clock idle;             // time since the last key was down
	static sf::Clock pop;              // time since the bubble changed
	static bool was_down[256];
	static sf::Clock clock;            // timestamps for press times
	struct Held { int vk; sf::Int32 since; };
	static std::vector<Held> held;     // non-modifier keys currently down, in press order

	static bool is_mod(int vk)
	{
		return vk == VK_LSHIFT || vk == VK_RSHIFT || vk == VK_LCONTROL || vk == VK_RCONTROL ||
			vk == VK_LMENU || vk == VK_RMENU || vk == VK_LWIN || vk == VK_RWIN;
	}

	static bool skip(int vk)
	{
		// mouse buttons, generic modifier codes (the left/right ones are used), IME / packet codes
		return vk < 8 || vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU ||
			vk == VK_PROCESSKEY || vk == VK_PACKET || vk >= 255;
	}

	static bool down(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }

	// The character this key types (unshifted) in the foreground window's keyboard layout, or 0.
	static wchar_t typed_char(int vk)
	{
		BYTE state[256] = { 0 };
		HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), NULL));
		wchar_t buf[8] = { 0 };
		// flag 4: do not change the keyboard state (keeps dead keys working for the user)
		int n = ToUnicodeEx(vk, MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, layout), state, buf, 8, 4, layout);
		return (n == 1 && buf[0] > 32) ? buf[0] : 0;
	}

	static sf::String key_name(int vk)
	{
		switch (vk)
		{
		case VK_RETURN: return "Enter";
		case VK_BACK: return "Backspace";
		case VK_TAB: return "Tab";
		case VK_ESCAPE: return "Esc";
		case VK_SPACE: return "Space";
		case VK_DELETE: return "Del";
		case VK_INSERT: return "Ins";
		case VK_HOME: return "Home";
		case VK_END: return "End";
		case VK_PRIOR: return "PgUp";
		case VK_NEXT: return "PgDn";
		case VK_CAPITAL: return "Caps";
		case VK_NUMLOCK: return "NumLock";
		case VK_SCROLL: return "ScrLk";
		case VK_PAUSE: return "Pause";
		case VK_SNAPSHOT: return "PrtSc";
		case VK_APPS: return "Menu";
		case VK_LSHIFT: case VK_RSHIFT: return "Shift";
		case VK_LCONTROL: case VK_RCONTROL: return "Ctrl";
		case VK_LMENU: case VK_RMENU: return "Alt";
		case VK_LWIN: case VK_RWIN: return "Win";
		case VK_MULTIPLY: return "Num *";
		case VK_ADD: return "Num +";
		case VK_SUBTRACT: return "Num -";
		case VK_DECIMAL: return "Num .";
		case VK_DIVIDE: return "Num /";
		case VK_VOLUME_MUTE: return "Mute";
		case VK_VOLUME_DOWN: return "Vol -";
		case VK_VOLUME_UP: return "Vol +";
		case VK_MEDIA_PLAY_PAUSE: return "Play";
		case VK_MEDIA_STOP: return "Stop";
		case VK_MEDIA_NEXT_TRACK: return "Next";
		case VK_MEDIA_PREV_TRACK: return "Prev";
		case VK_LEFT: return sf::String(static_cast<sf::Uint32>(0x2190));
		case VK_UP: return sf::String(static_cast<sf::Uint32>(0x2191));
		case VK_RIGHT: return sf::String(static_cast<sf::Uint32>(0x2192));
		case VK_DOWN: return sf::String(static_cast<sf::Uint32>(0x2193));
		}
		if (vk >= VK_F1 && vk <= VK_F24) return sf::String("F" + std::to_string(vk - VK_F1 + 1));
		if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return sf::String("Num " + std::to_string(vk - VK_NUMPAD0));
		if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return sf::String(static_cast<char>(vk));
		wchar_t c = typed_char(vk);
		if (c) return sf::String(static_cast<sf::Uint32>(towupper(c)));
		// anything else: Windows' own name for the key, or its code so the bubble is never empty
		UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
		wchar_t name[64] = { 0 };
		if (sc && GetKeyNameTextW(static_cast<LONG>(sc << 16), name, 64) > 0) return sf::String(name);
		char hex[16];
		std::snprintf(hex, sizeof hex, "Key %02X", vk);
		return hex;
	}

	// Label for a press: modifiers that are down, keys held for hold_ms, then the new key (if any).
	static sf::String chord(int fresh)
	{
		sf::String s;
		auto add = [&s](const sf::String& t) { if (!s.isEmpty()) s += " + "; s += t; };
		if (was_down[VK_LCONTROL] || was_down[VK_RCONTROL]) add("Ctrl");
		if (was_down[VK_LMENU] || was_down[VK_RMENU]) add("Alt");
		if (was_down[VK_LSHIFT] || was_down[VK_RSHIFT]) add("Shift");
		if (was_down[VK_LWIN] || was_down[VK_RWIN]) add("Win");
		const sf::Int32 now = clock.getElapsedTime().asMilliseconds();
		for (const Held& h : held)
			if (h.vk != fresh && now - h.since >= hold_ms) add(key_name(h.vk));
		if (fresh) add(key_name(fresh));
		return s;
	}

	void apply_config()
	{
		const Json::Value& b = data::cfg["keyboard"]["bubble"];
		const float w = static_cast<float>(data::cfg["decoration"]["window_size"][0].asInt());
		enabled = b.get("enable", true).asBool();
		center_x = static_cast<float>(b.get("x", static_cast<int>(w / 2)).asInt());
		top_y = static_cast<float>(b.get("y", 12).asInt());
		tail_x = static_cast<float>(b.get("tail_x", static_cast<int>(center_x)).asInt());
		tail_y = static_cast<float>(b.get("tail_y", 100).asInt());
		font_size = static_cast<unsigned>(std::max(8, b.get("font_size", 30).asInt()));
		timeout_ms = std::max(300, b.get("timeout_ms", 2500).asInt());
		max_chars = static_cast<std::size_t>(std::max(4, b.get("max_chars", 24).asInt()));
		hold_ms = std::max(0, b.get("hold_ms", 200).asInt());
	}

	void preview()
	{
		if (text.isEmpty()) text = "Bubble";
		idle.restart();
	}

	void init()
	{
		apply_config();
		text.clear();
		held.clear();
		for (int vk = 0; vk < 256; vk++)
			was_down[vk] = !skip(vk) && down(vk);
	}

	static sf::ConvexShape rounded_rect(float x, float y, float w, float h, float r)
	{
		const int seg = 8;
		sf::ConvexShape s(4 * (seg + 1));
		// corners top-right, bottom-right, bottom-left, top-left, walked clockwise (y points down)
		const float cx[4] = { x + w - r, x + w - r, x + r, x + r };
		const float cy[4] = { y + r, y + h - r, y + h - r, y + r };
		const float start[4] = { -90.f, 0.f, 90.f, 180.f };
		int i = 0;
		for (int c = 0; c < 4; c++)
			for (int k = 0; k <= seg; k++)
			{
				float a = (start[c] + 90.f * k / seg) * 3.14159265f / 180.f;
				s.setPoint(i++, sf::Vector2f(cx[c] + r * std::cos(a), cy[c] + r * std::sin(a)));
			}
		return s;
	}

	static sf::ConvexShape triangle(sf::Vector2f a, sf::Vector2f b, sf::Vector2f c)
	{
		sf::ConvexShape t(3);
		t.setPoint(0, a);
		t.setPoint(1, b);
		t.setPoint(2, c);
		return t;
	}

	void draw()
	{
		if (!enabled) return;
		// read every key first, then build one label: Ctrl and C landing in the same frame give
		// a single "Ctrl + C" bubble rather than "Ctrl" replaced by "Ctrl + C"
		const sf::Int32 now = clock.getElapsedTime().asMilliseconds();
		bool pressed = false, any_down = false;
		int fresh = 0;   // newest non-modifier key pressed this frame
		for (int vk = 0; vk < 256; vk++)
		{
			if (skip(vk)) continue;
			bool d = down(vk);
			if (d && !was_down[vk])
			{
				pressed = true;
				if (!is_mod(vk))
				{
					held.push_back({ vk, now });
					fresh = vk;
				}
			}
			else if (!d && was_down[vk])
				held.erase(std::remove_if(held.begin(), held.end(), [vk](const Held& h) { return h.vk == vk; }), held.end());
			was_down[vk] = d;
			any_down = any_down || d;
		}
		if (pressed)
		{
			text = chord(fresh);
			pop.restart();
		}
		if (any_down) idle.restart();   // a held key keeps its bubble up

		sf::Int32 left = timeout_ms - idle.getElapsedTime().asMilliseconds();
		if (left <= 0) text.clear();
		if (text.isEmpty()) return;
		const sf::Uint8 alpha = static_cast<sf::Uint8>(255 * std::min(1.f, static_cast<float>(left) / FADE_MS));
		auto faded = [alpha](sf::Color c) { c.a = static_cast<sf::Uint8>(c.a * alpha / 255); return c; };

		sf::String shown = text;
		if (shown.getSize() > max_chars)
			shown = sf::String("..") + shown.substring(shown.getSize() - max_chars);

		sf::Text label(shown, catfont, font_size);
		const sf::FloatRect tb = label.getLocalBounds();
		const sf::FloatRect ref = sf::Text("Agy", catfont, font_size).getLocalBounds();
		const float padx = font_size * 0.6f, pady = font_size * 0.35f;
		const float w = std::max(tb.left + tb.width, static_cast<float>(font_size)) + 2 * padx;
		const float h = ref.top + ref.height + 2 * pady;
		const float view_w = window.getView().getSize().x;
		const float x = std::max(6.f, std::min(center_x - w / 2, view_w - 6.f - w));
		const float y = top_y;
		const float r = std::min(18.f, h / 2);

		// tail first, then the bubble over its base, then a fill-only patch hiding the seam
		const float half = 11.f;
		const float bx = std::max(x + r + half, std::min(tail_x, x + w - r - half));
		const sf::Vector2f tip(tail_x, std::max(tail_y, y + h + 8));

		// each new key pops in as a new bubble, growing out of the tail tip
		const float t = std::min(1.f, pop.getElapsedTime().asMilliseconds() / static_cast<float>(POP_MS));
		const float k = 0.75f + 0.25f * (1.f - (1.f - t) * (1.f - t));
		sf::RenderStates st;
		st.transform.scale(k, k, tip.x, tip.y);

		sf::ConvexShape tail = triangle({ bx - half, y + h - 1 }, { bx + half, y + h - 1 }, tip);
		tail.setFillColor(faded(FILL));
		tail.setOutlineColor(faded(LINE));
		tail.setOutlineThickness(OUTLINE);
		window.draw(tail, st);

		sf::ConvexShape body = rounded_rect(x, y, w, h, r);
		body.setFillColor(faded(FILL));
		body.setOutlineColor(faded(LINE));
		body.setOutlineThickness(OUTLINE);
		window.draw(body, st);

		sf::ConvexShape patch = triangle({ bx - half + 2.f, y + h - 4 }, { bx + half - 2.f, y + h - 4 },
			{ tip.x + (bx - tip.x) * 0.25f, tip.y + (y + h - tip.y) * 0.25f });
		patch.setFillColor(faded(FILL));
		window.draw(patch, st);

		label.setFillColor(faded(INK));
		label.setPosition(x + padx - tb.left, y + pady);
		window.draw(label, st);

#ifdef BCM_ALPHA_DUMP
		// debug: save the frame with its alpha channel once, to check OBS "Allow Transparency"
		static bool dumped = false;
		if (!dumped && idle.getElapsedTime().asMilliseconds() > 300)
		{
			sf::Texture tex;
			tex.create(window.getSize().x, window.getSize().y);
			tex.update(window);
			tex.copyToImage().saveToFile("alpha_dump.png");
			dumped = true;
		}
#endif
	}
}
