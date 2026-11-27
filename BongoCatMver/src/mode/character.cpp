// Character packs for keyboard mode: loading, drawing, the transform view and importing.
#include "header.hpp"
#include "character.h"

#include <wincodec.h>

#include <algorithm>
#include <cstdlib>
#include <memory>

namespace character
{
	static const float BUBBLE_AREA = 96.f;   // room kept above the character for the speech bubble
	static const float MARGIN = 8.f;
	static const int MAX_FRAMES = 64;

	static std::unique_ptr<sf::Texture> idle_tex;
	static std::vector<std::unique_ptr<sf::Texture>> type_tex;
	static sf::Vector2f frame_size;          // largest frame, in pixels
	static int current = 0;                  // typing frame shown while a key is held
	static bool was_down[256];

	static bool file_exists(const std::string& path)
	{
		DWORD a = GetFileAttributesA(path.c_str());
		return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
	}

	static std::unique_ptr<sf::Texture> load_tex(const std::string& path)
	{
		std::unique_ptr<sf::Texture> t(new sf::Texture());
		if (!t->loadFromFile(path)) return nullptr;
		t->setSmooth(true);
		return t;
	}

	void unload()
	{
		idle_tex.reset();
		type_tex.clear();
	}

	bool active() { return idle_tex != nullptr; }

	bool load(const std::string& name)
	{
		unload();
		const std::string dir = "characters/" + name + "/";
		if (name.empty() || !file_exists(dir + "idle.png")) return false;
		idle_tex = load_tex(dir + "idle.png");
		if (!idle_tex) return false;
		for (int i = 0; i < MAX_FRAMES; i++)
		{
			std::string p = dir + "type_" + std::to_string(i) + ".png";
			if (!file_exists(p)) break;
			std::unique_ptr<sf::Texture> t = load_tex(p);
			if (t) type_tex.push_back(std::move(t));
		}
		frame_size = sf::Vector2f(idle_tex->getSize());
		for (auto& t : type_tex)
		{
			frame_size.x = std::max(frame_size.x, static_cast<float>(t->getSize().x));
			frame_size.y = std::max(frame_size.y, static_cast<float>(t->getSize().y));
		}
		current = 0;
		for (int vk = 0; vk < 256; vk++) was_down[vk] = false;
		return true;
	}

	// Scale and top-left corner that fit the character below the bubble area, bottom-centred.
	static float fit(sf::Vector2f& pos)
	{
		const sf::Vector2f win = window.getDefaultView().getSize();
		const float top = std::min(BUBBLE_AREA, win.y / 4);
		const float s = std::min((win.x - 2 * MARGIN) / frame_size.x, (win.y - top - MARGIN) / frame_size.y);
		pos = sf::Vector2f(win.x / 2 - frame_size.x * s / 2, win.y - MARGIN - frame_size.y * s);
		return s;
	}

	sf::Vector2f pivot()
	{
		if (!active()) return window.getDefaultView().getCenter();
		sf::Vector2f pos;
		float s = fit(pos);
		return pos + frame_size * s / 2.f;
	}

	void draw()
	{
		if (!active()) return;
		bool pressed = false, any_down = false;
		for (int vk = 8; vk < 255; vk++)
		{
			if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) continue;   // left/right codes are used
			bool d = (GetKeyState(vk) & 0x8000) != 0;
			pressed = pressed || (d && !was_down[vk]);
			any_down = any_down || d;
			was_down[vk] = d;
		}
		const int n = static_cast<int>(type_tex.size());
		if (pressed && n > 1)
		{
			// a different frame on every press, so even one key tapped repeatedly animates
			int next = std::rand() % (n - 1);
			current = next >= current ? next + 1 : next;
		}

		const sf::Texture& tex = (any_down && n > 0) ? *type_tex[std::min(current, n - 1)] : *idle_tex;
		sf::Vector2f pos;
		const float s = fit(pos);
		sf::Sprite sp(tex);
		sp.setScale(s, s);
		sp.setPosition(pos.x + (frame_size.x - tex.getSize().x) * s / 2, pos.y + (frame_size.y - tex.getSize().y) * s);
		window.draw(sp);
	}

	sf::View view(sf::Vector2f p)
	{
		const sf::View def = window.getDefaultView();
		const sf::Vector2f win = def.getSize();
		const Json::Value& t = data::cfg["transform"];
		const float k = std::max(5, t["scale"].asInt()) / 100.f;
		float angle = static_cast<float>(t["rotation"].asInt());
		const bool fh = t["flip_h"].asBool(), fv = t["flip_v"].asBool();
		const sf::Vector2f off(static_cast<float>(t["offset"][0].asInt()), static_cast<float>(t["offset"][1].asInt()));

		// Wanted on screen: q = p + off + M (x - p), with M = R(angle) * F * k.
		// Both flips equal a half turn, and a vertical flip is a horizontal one plus a half turn,
		// so F is reduced to "mirror x or not", which a view expresses with a negative width.
		const bool mirror = fh != fv;
		if (fv) angle += 180.f;
		sf::Transform m;
		m.rotate(angle);
		if (mirror) m.scale(-1.f, 1.f);
		m.scale(k, k);
		// A view maps x to win/2 + M (x - centre); solve for the centre.
		const sf::Vector2f c = p + m.getInverse().transformPoint(win / 2.f - p - off);

		sf::View v(c, sf::Vector2f(mirror ? -win.x / k : win.x / k, win.y / k));
		v.setRotation(mirror ? angle : -angle);
		v.setViewport(def.getViewport());
		return v;
	}

	std::vector<std::string> list()
	{
		std::vector<std::string> names;
		WIN32_FIND_DATAA fd;
		HANDLE h = FindFirstFileA("characters\\*", &fd);
		if (h == INVALID_HANDLE_VALUE) return names;
		do
		{
			std::string n = fd.cFileName;
			if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && n != "." && n != ".." &&
				file_exists("characters/" + n + "/idle.png"))
				names.push_back(n);
		} while (FindNextFileA(h, &fd));
		FindClose(h);
		std::sort(names.begin(), names.end());
		return names;
	}

	// ---------------------------------------------------------------- import

	static UINT meta_uint(IWICMetadataQueryReader* q, const wchar_t* name)
	{
		PROPVARIANT v;
		PropVariantInit(&v);
		UINT r = 0;
		if (SUCCEEDED(q->GetMetadataByName(name, &v)))
		{
			if (v.vt == VT_UI1) r = v.bVal;
			else if (v.vt == VT_UI2) r = v.uiVal;
			else if (v.vt == VT_UI4) r = v.ulVal;
		}
		PropVariantClear(&v);
		return r;
	}

	// Decode every frame of an image file to RGBA. GIF frames are composited the way they
	// play (frame offsets and disposal), other formats give their frames as they are.
	static bool decode(IWICImagingFactory* wic, const std::wstring& path, std::vector<sf::Image>& out, std::wstring& err)
	{
		IWICBitmapDecoder* dec = nullptr;
		if (FAILED(wic->CreateDecoderFromFilename(path.c_str(), NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)))
		{
			err = L"Tidak bisa membaca gambar:\n" + path;
			return false;
		}
		UINT count = 0, cw = 0, ch = 0;
		dec->GetFrameCount(&count);
		IWICMetadataQueryReader* dq = nullptr;
		if (SUCCEEDED(dec->GetMetadataQueryReader(&dq)))
		{
			cw = meta_uint(dq, L"/logscrdesc/Width");
			ch = meta_uint(dq, L"/logscrdesc/Height");
			dq->Release();
		}
		const bool gif = cw > 0 && ch > 0;
		std::vector<sf::Uint8> canvas, saved;
		const size_t before = out.size();
		for (UINT i = 0; i < count; i++)
		{
			IWICBitmapFrameDecode* fr = nullptr;
			if (FAILED(dec->GetFrame(i, &fr))) continue;
			UINT w = 0, h = 0, left = 0, top = 0, disposal = 0;
			fr->GetSize(&w, &h);
			IWICMetadataQueryReader* q = nullptr;
			if (gif && SUCCEEDED(fr->GetMetadataQueryReader(&q)))
			{
				left = meta_uint(q, L"/imgdesc/Left");
				top = meta_uint(q, L"/imgdesc/Top");
				disposal = meta_uint(q, L"/grctlext/Disposal");
				q->Release();
			}
			std::vector<sf::Uint8> px(static_cast<size_t>(w) * h * 4);
			IWICFormatConverter* cv = nullptr;
			HRESULT hr = wic->CreateFormatConverter(&cv);
			if (SUCCEEDED(hr))
				hr = cv->Initialize(fr, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom);
			if (SUCCEEDED(hr))
				hr = cv->CopyPixels(NULL, w * 4, static_cast<UINT>(px.size()), px.data());
			if (cv) cv->Release();
			fr->Release();
			if (FAILED(hr) || w == 0 || h == 0) continue;

			sf::Image im;
			if (!gif)
			{
				im.create(w, h, px.data());
				out.push_back(im);
				continue;
			}
			if (canvas.empty()) canvas.assign(static_cast<size_t>(cw) * ch * 4, 0);
			if (disposal == 3) saved = canvas;
			for (UINT y = 0; y < h && top + y < ch; y++)
				for (UINT x = 0; x < w && left + x < cw; x++)
				{
					const sf::Uint8* s = &px[(static_cast<size_t>(y) * w + x) * 4];
					if (s[3] == 0) continue;
					std::copy(s, s + 4, &canvas[(static_cast<size_t>(top + y) * cw + left + x) * 4]);
				}
			im.create(cw, ch, canvas.data());
			out.push_back(im);
			if (disposal == 2)
			{
				for (UINT y = top; y < top + h && y < ch; y++)
					for (UINT x = left; x < left + w && x < cw; x++)
						std::fill_n(&canvas[(static_cast<size_t>(y) * cw + x) * 4], 4, 0);
			}
			else if (disposal == 3)
				canvas = saved;
		}
		dec->Release();
		if (out.size() == before)
		{
			err = L"Gambar tidak berisi frame yang bisa dibaca:\n" + path;
			return false;
		}
		return true;
	}

	static void remove_pack_images(const std::string& dir)
	{
		DeleteFileA((dir + "idle.png").c_str());
		WIN32_FIND_DATAA fd;
		HANDLE h = FindFirstFileA((dir + "type_*.png").c_str(), &fd);
		if (h == INVALID_HANDLE_VALUE) return;
		do DeleteFileA((dir + fd.cFileName).c_str());
		while (FindNextFileA(h, &fd));
		FindClose(h);
	}

	bool import_pack(const std::string& name, const std::wstring& idle_path,
		const std::vector<std::wstring>& frame_paths, std::wstring& err, int& frame_count)
	{
		if (name.empty()) { err = L"Nama karakter belum diisi."; return false; }
		if (idle_path.empty() && frame_paths.empty()) { err = L"Pilih gambar idle atau frame mengetik dulu."; return false; }

		HRESULT co = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
		IWICImagingFactory* wic = nullptr;
		if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory,
			reinterpret_cast<void**>(&wic))))
		{
			err = L"Windows Imaging Component tidak tersedia.";
			if (SUCCEEDED(co)) CoUninitialize();
			return false;
		}
		std::vector<sf::Image> idle, frames;
		bool ok = idle_path.empty() || decode(wic, idle_path, idle, err);
		for (size_t i = 0; ok && i < frame_paths.size(); i++)
			ok = decode(wic, frame_paths[i], frames, err);
		wic->Release();
		if (SUCCEEDED(co)) CoUninitialize();
		if (!ok) return false;

		if (frames.empty()) frames.push_back(idle[0]);
		if (idle.empty()) idle.push_back(frames[0]);
		if (static_cast<int>(frames.size()) > MAX_FRAMES)
		{
			// a long GIF: keep frames spread evenly over the animation
			std::vector<sf::Image> picked;
			for (int i = 0; i < MAX_FRAMES; i++)
				picked.push_back(frames[i * frames.size() / MAX_FRAMES]);
			frames.swap(picked);
		}

		// all frames share one canvas, aligned bottom-centre, cropped to what is visible in any of them
		std::vector<const sf::Image*> all;
		all.push_back(&idle[0]);
		for (const sf::Image& f : frames) all.push_back(&f);
		unsigned mw = 0, mh = 0;
		for (const sf::Image* im : all)
		{
			mw = std::max(mw, im->getSize().x);
			mh = std::max(mh, im->getSize().y);
		}
		unsigned x0 = mw, y0 = mh, x1 = 0, y1 = 0;
		for (const sf::Image* im : all)
		{
			const unsigned w = im->getSize().x, h = im->getSize().y, ox = (mw - w) / 2, oy = mh - h;
			const sf::Uint8* px = im->getPixelsPtr();
			for (unsigned y = 0; y < h; y++)
				for (unsigned x = 0; x < w; x++)
					if (px[(static_cast<size_t>(y) * w + x) * 4 + 3] > 8)
					{
						x0 = std::min(x0, ox + x); x1 = std::max(x1, ox + x + 1);
						y0 = std::min(y0, oy + y); y1 = std::max(y1, oy + y + 1);
					}
		}
		if (x1 <= x0 || y1 <= y0) { err = L"Semua gambar transparan, tidak ada karakter yang terlihat."; return false; }

		auto crop = [&](const sf::Image& im) {
			const unsigned w = im.getSize().x, h = im.getSize().y, ox = (mw - w) / 2, oy = mh - h;
			sf::Image o;
			o.create(x1 - x0, y1 - y0, sf::Color::Transparent);
			for (unsigned y = y0; y < y1; y++)
				for (unsigned x = x0; x < x1; x++)
					if (x >= ox && x < ox + w && y >= oy && y < oy + h)
						o.setPixel(x - x0, y - y0, im.getPixel(x - ox, y - oy));
			return o;
		};

		CreateDirectoryA("characters", NULL);
		const std::string dir = "characters/" + name + "/";
		CreateDirectoryA(dir.c_str(), NULL);
		remove_pack_images(dir);
		if (!crop(idle[0]).saveToFile(dir + "idle.png"))
		{
			err = L"Gagal menyimpan ke folder characters.";
			return false;
		}
		for (size_t i = 0; i < frames.size(); i++)
			crop(frames[i]).saveToFile(dir + "type_" + std::to_string(i) + ".png");
		frame_count = static_cast<int>(frames.size());
		return true;
	}
}
