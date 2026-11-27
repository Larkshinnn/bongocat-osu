// Settings window: character pack choice and import, character transform, speech bubble,
// shortcuts. Native Win32 controls; changes apply live and are saved to config.json.
#include "header.hpp"
#include "settings_window.h"
#include "character.h"
#include "key_bubble.h"

#include <commctrl.h>
#include <shellapi.h>
#include <shlwapi.h>

#include <algorithm>
#include <functional>

namespace settings
{
	enum
	{
		ID_CHAR = 100, ID_OPEN_FOLDER, ID_NAME, ID_PICK_IDLE, ID_PICK_FRAMES, ID_IMPORT,
		ID_FLIP_H, ID_FLIP_V, ID_RESET, ID_BUBBLE_ON, ID_CLOSE,
		ID_SLIDER = 200, ID_HOTKEY = 300
	};

	static const wchar_t* CLASS_NAME = L"BongoCatSettings";
	static const wchar_t* CLASSIC = L"Klasik (img/keyboard)";
	static const wchar_t DEGREE[] = { 0xB0, 0 };

	static HWND wnd = NULL, status = NULL, combo = NULL, name_edit = NULL, idle_label = NULL, frames_label = NULL;
	static HWND flip_h = NULL, flip_v = NULL, bubble_on = NULL;
	static HFONT font = NULL;
	static bool syncing = false;      // controls being filled from the config: ignore their notifications
	static bool dirty = false;        // config changed, not saved yet
	static sf::Clock dirty_clock;
	static bool reload_pending = false;
	static std::wstring idle_path;
	static std::vector<std::wstring> frame_paths;
	static std::vector<std::string> packs;   // combo items after CLASSIC

	struct Slider
	{
		const wchar_t* label;
		int lo, hi;
		const wchar_t* unit;
		std::function<Json::Value& ()> value;
		bool bubble;                  // a bubble setting: refresh and preview the bubble
		HWND bar, text;
	};
	static std::vector<Slider> sliders;

	struct Shortcut { const char* key; const wchar_t* label; HWND ctrl; bool was_down; };
	static Shortcut shortcuts[] = {
		{ "flip_h", L"Flip horizontal", NULL, false },
		{ "flip_v", L"Flip vertikal", NULL, false },
		{ "rotate_left", L"Putar kiri", NULL, false },
		{ "rotate_right", L"Putar kanan", NULL, false },
		{ "reset", L"Reset transform", NULL, false },
		{ "settings", L"Buka settings", NULL, false },
	};
	static const int SHORTCUTS = sizeof(shortcuts) / sizeof(shortcuts[0]);

	// ---------------------------------------------------------------- config

	static void save()
	{
		Json::StreamWriterBuilder wb;
		wb["indentation"] = "    ";
		wb["commentStyle"] = "None";
		std::ofstream f("config.json", std::ios::binary);
		f << Json::writeString(wb, data::cfg) << "\n";
		dirty = false;
		if (status) SetWindowTextW(status, f.good() ? L"Tersimpan ke config.json." : L"Gagal menyimpan config.json!");
	}

	static void changed()
	{
		dirty = true;
		dirty_clock.restart();
	}

	static void set_status(const std::wstring& s)
	{
		if (status) SetWindowTextW(status, s.c_str());
	}

	static Json::Value& tf() { return data::cfg["transform"]; }
	static int win_w() { return data::cfg["decoration"]["window_size"][0].asInt(); }
	static int win_h() { return data::cfg["decoration"]["window_size"][1].asInt(); }

	// ---------------------------------------------------------------- shortcuts

	static bool is_ext(int vk)
	{
		return (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE || vk == VK_DIVIDE || vk == VK_NUMLOCK;
	}

	static WORD to_hotkey(const Json::Value& keys)
	{
		BYTE mods = 0, key = 0;
		for (const Json::Value& v : keys)
		{
			int vk = v.asInt();
			if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) mods |= HOTKEYF_SHIFT;
			else if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL) mods |= HOTKEYF_CONTROL;
			else if (vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) mods |= HOTKEYF_ALT;
			else key = static_cast<BYTE>(vk);
		}
		if (is_ext(key)) mods |= HOTKEYF_EXT;
		return MAKEWORD(key, mods);
	}

	static Json::Value from_hotkey(WORD hk)
	{
		Json::Value keys(Json::arrayValue);
		BYTE key = LOBYTE(hk), mods = HIBYTE(hk);
		if (!key) return keys;   // no key (or modifiers only): shortcut off
		if (mods & HOTKEYF_CONTROL) keys.append(VK_CONTROL);
		if (mods & HOTKEYF_SHIFT) keys.append(VK_SHIFT);
		if (mods & HOTKEYF_ALT) keys.append(VK_MENU);
		keys.append(key);
		return keys;
	}

	static void sync_controls();

	static void run_action(const std::string& a)
	{
		Json::Value& t = tf();
		const int step = std::max(1, t["rotate_step"].asInt());
		auto wrap = [](int deg) { deg %= 360; if (deg > 180) deg -= 360; if (deg <= -180) deg += 360; return deg; };
		if (a == "flip_h") t["flip_h"] = !t["flip_h"].asBool();
		else if (a == "flip_v") t["flip_v"] = !t["flip_v"].asBool();
		else if (a == "rotate_left") t["rotation"] = wrap(t["rotation"].asInt() - step);
		else if (a == "rotate_right") t["rotation"] = wrap(t["rotation"].asInt() + step);
		else if (a == "reset")
		{
			t["flip_h"] = false;
			t["flip_v"] = false;
			t["rotation"] = 0;
			t["scale"] = 100;
			t["offset"][0] = 0;
			t["offset"][1] = 0;
		}
		else if (a == "settings")
		{
			open();
			return;
		}
		changed();
		sync_controls();
	}

	static bool down(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }

	void tick()
	{
		// shortcuts are read globally, like the keys the character reacts to; not while the
		// settings window has focus, so typing a new shortcut there does not fire the old one
		const bool typing_here = wnd && GetForegroundWindow() == wnd;
		for (Shortcut& s : shortcuts)
		{
			const Json::Value& keys = data::cfg["hotkeys"][s.key];
			bool all = keys.size() > 0;
			for (const Json::Value& v : keys) all = all && down(v.asInt());
			if (all && !s.was_down && !typing_here) run_action(s.key);
			s.was_down = all;
		}
		if (dirty && dirty_clock.getElapsedTime() > sf::milliseconds(700)) save();
	}

	bool take_reload()
	{
		bool r = reload_pending;
		reload_pending = false;
		return r;
	}

	// ---------------------------------------------------------------- controls

	static HWND add(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id = 0, DWORD ex = 0)
	{
		HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, wnd,
			reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(NULL), NULL);
		SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
		return c;
	}

	static void group(const wchar_t* title, int x, int y, int w, int h)
	{
		add(L"BUTTON", title, BS_GROUPBOX, x, y, w, h);
	}

	static void label(const wchar_t* text, int x, int y, int w, int h = 20)
	{
		add(L"STATIC", text, SS_LEFT, x, y + 3, w, h);
	}

	static void slider_row(int x, int y, const wchar_t* text, int lo, int hi, const wchar_t* unit,
		std::function<Json::Value& ()> value, bool bubble = false)
	{
		Slider s{ text, lo, hi, unit, value, bubble, NULL, NULL };
		label(text, x, y, 108);
		s.bar = add(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, x + 106, y, 186, 26,
			ID_SLIDER + static_cast<int>(sliders.size()));
		SendMessageW(s.bar, TBM_SETRANGEMIN, FALSE, lo);
		SendMessageW(s.bar, TBM_SETRANGEMAX, TRUE, hi);
		SendMessageW(s.bar, TBM_SETPAGESIZE, 0, std::max(1, (hi - lo) / 20));
		s.text = add(L"STATIC", L"", SS_LEFT, x + 296, y + 4, 66, 20);
		sliders.push_back(s);
	}

	static void show_value(const Slider& s, int v)
	{
		SetWindowTextW(s.text, (std::to_wstring(v) + s.unit).c_str());
	}

	static void fill_combo()
	{
		packs = character::list();
		SendMessageW(combo, CB_RESETCONTENT, 0, 0);
		SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(CLASSIC));
		int sel = 0;
		const std::string cur = data::cfg["keyboard"]["character"].asString();
		for (size_t i = 0; i < packs.size(); i++)
		{
			std::wstring w(packs[i].begin(), packs[i].end());
			SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(w.c_str()));
			if (packs[i] == cur) sel = static_cast<int>(i) + 1;
		}
		SendMessageW(combo, CB_SETCURSEL, sel, 0);
	}

	static void sync_controls()
	{
		if (!wnd) return;
		syncing = true;
		const Json::Value& t = tf();
		SendMessageW(flip_h, BM_SETCHECK, t["flip_h"].asBool() ? BST_CHECKED : BST_UNCHECKED, 0);
		SendMessageW(flip_v, BM_SETCHECK, t["flip_v"].asBool() ? BST_CHECKED : BST_UNCHECKED, 0);
		SendMessageW(bubble_on, BM_SETCHECK, data::cfg["keyboard"]["bubble"]["enable"].asBool() ? BST_CHECKED : BST_UNCHECKED, 0);
		for (Slider& s : sliders)
		{
			int v = s.value().asInt();
			SendMessageW(s.bar, TBM_SETPOS, TRUE, v);
			show_value(s, v);
		}
		for (Shortcut& s : shortcuts)
			SendMessageW(s.ctrl, HKM_SETHOTKEY, to_hotkey(data::cfg["hotkeys"][s.key]), 0);
		syncing = false;
	}

	static void create_controls()
	{
		sliders.clear();
		const int W = win_w(), H = win_h();

		// left column: character
		int gx = 12;
		group(L"Karakter", gx, 8, 372, 214);
		combo = add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, gx + 12, 30, 240, 300, ID_CHAR);
		add(L"BUTTON", L"Buka folder", BS_PUSHBUTTON | WS_TABSTOP, gx + 258, 29, 102, 26, ID_OPEN_FOLDER);
		label(L"Import karakter baru (PNG / JPG / BMP / GIF):", gx + 12, 64, 348);
		label(L"Nama", gx + 12, 90, 60);
		name_edit = add(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, gx + 76, 90, 284, 24, ID_NAME, WS_EX_CLIENTEDGE);
		add(L"BUTTON", L"Gambar idle...", BS_PUSHBUTTON | WS_TABSTOP, gx + 12, 120, 144, 26, ID_PICK_IDLE);
		idle_label = add(L"STATIC", L"(opsional) pose saat diam", SS_LEFT | SS_ENDELLIPSIS, gx + 164, 125, 196, 20);
		add(L"BUTTON", L"Frame mengetik...", BS_PUSHBUTTON | WS_TABSTOP, gx + 12, 152, 144, 26, ID_PICK_FRAMES);
		frames_label = add(L"STATIC", L"boleh banyak file / GIF", SS_LEFT | SS_ENDELLIPSIS, gx + 164, 157, 196, 20);
		add(L"BUTTON", L"Import", BS_PUSHBUTTON | WS_TABSTOP, gx + 12, 184, 144, 26, ID_IMPORT);
		label(L"Tiap tombol = frame acak", gx + 164, 186, 196);

		group(L"Transform karakter", gx, 230, 372, 222);
		flip_h = add(L"BUTTON", L"Flip horizontal", BS_AUTOCHECKBOX | WS_TABSTOP, gx + 12, 254, 150, 22, ID_FLIP_H);
		flip_v = add(L"BUTTON", L"Flip vertikal", BS_AUTOCHECKBOX | WS_TABSTOP, gx + 180, 254, 150, 22, ID_FLIP_V);
		slider_row(gx + 12, 284, L"Rotasi", -180, 180, DEGREE, [] () -> Json::Value& { return tf()["rotation"]; });
		slider_row(gx + 12, 314, L"Skala", 10, 300, L"%", [] () -> Json::Value& { return tf()["scale"]; });
		slider_row(gx + 12, 344, L"Geser X", -W, W, L" px", [] () -> Json::Value& { return tf()["offset"][0]; });
		slider_row(gx + 12, 374, L"Geser Y", -H, H, L" px", [] () -> Json::Value& { return tf()["offset"][1]; });
		add(L"BUTTON", L"Reset transform", BS_PUSHBUTTON | WS_TABSTOP, gx + 12, 410, 130, 26, ID_RESET);
		label(L"Bubble tidak ikut berubah", gx + 150, 412, 210);

		label(L"Shortcut tetap jalan walau jendela lain yang aktif.\nSemua perubahan otomatis tersimpan ke config.json.",
			gx + 4, 462, 372, 40);

		// right column: bubble and shortcuts
		gx = 396;
		group(L"Bubble", gx, 8, 372, 276);
		bubble_on = add(L"BUTTON", L"Tampilkan bubble", BS_AUTOCHECKBOX | WS_TABSTOP, gx + 12, 30, 200, 22, ID_BUBBLE_ON);
		auto b = [](const char* k) { return [k] () -> Json::Value& { return data::cfg["keyboard"]["bubble"][k]; }; };
		slider_row(gx + 12, 58, L"Ukuran huruf", 10, 80, L"", b("font_size"), true);
		slider_row(gx + 12, 88, L"Hilang setelah", 500, 10000, L" ms", b("timeout_ms"), true);
		slider_row(gx + 12, 118, L"Batas hold", 0, 1000, L" ms", b("hold_ms"), true);
		slider_row(gx + 12, 148, L"Posisi X", 0, W, L"", b("x"), true);
		slider_row(gx + 12, 178, L"Posisi Y", 0, H, L"", b("y"), true);
		slider_row(gx + 12, 208, L"Ekor ke X", 0, W, L"", b("tail_x"), true);
		slider_row(gx + 12, 238, L"Ekor ke Y", 0, H, L"", b("tail_y"), true);

		group(L"Shortcut (klik lalu tekan kombinasi baru)", gx, 292, 372, 210);
		for (int i = 0; i < SHORTCUTS; i++)
		{
			label(shortcuts[i].label, gx + 12, 316 + i * 30, 130);
			shortcuts[i].ctrl = add(HOTKEY_CLASSW, L"", WS_TABSTOP, gx + 150, 316 + i * 30, 210, 24, ID_HOTKEY + i);
		}

		status = add(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, 16, 522, 640, 20);
		add(L"BUTTON", L"Tutup", BS_PUSHBUTTON | WS_TABSTOP, 680, 516, 88, 28, ID_CLOSE);

		fill_combo();
		sync_controls();
		if (data::cfg["mode"].asInt() != 2)
			set_status(L"Pilihan karakter dan bubble dipakai di mode keyboard (mode 2).");
	}

	// ---------------------------------------------------------------- actions

	static bool pick_files(bool multi, std::vector<std::wstring>& out)
	{
		std::vector<wchar_t> buf(65536, 0);
		OPENFILENAMEW ofn;
		ZeroMemory(&ofn, sizeof ofn);
		ofn.lStructSize = sizeof ofn;
		ofn.hwndOwner = wnd;
		ofn.lpstrFilter = L"Gambar (PNG, JPG, BMP, GIF)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0Semua file\0*.*\0";
		ofn.lpstrFile = buf.data();
		ofn.nMaxFile = static_cast<DWORD>(buf.size());
		// OFN_NOCHANGEDIR: the app opens config.json, img/ and characters/ relative to the working directory
		ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER | (multi ? OFN_ALLOWMULTISELECT : 0);
		if (!GetOpenFileNameW(&ofn)) return false;
		out.clear();
		std::wstring first = buf.data();
		const wchar_t* p = buf.data() + first.size() + 1;
		if (!*p)
			out.push_back(first);
		else
			for (; *p; p += wcslen(p) + 1)
				out.push_back(first + L"\\" + p);
		// natural order, so frame2 comes before frame10
		std::sort(out.begin(), out.end(), [](const std::wstring& a, const std::wstring& b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; });
		return true;
	}

	static std::wstring file_name(const std::wstring& path)
	{
		size_t i = path.find_last_of(L"\\/");
		return i == std::wstring::npos ? path : path.substr(i + 1);
	}

	static std::string pack_name()
	{
		wchar_t buf[128] = { 0 };
		GetWindowTextW(name_edit, buf, 128);
		std::string n;
		for (const wchar_t* p = buf; *p; p++)
			if ((*p >= L'a' && *p <= L'z') || (*p >= L'A' && *p <= L'Z') || (*p >= L'0' && *p <= L'9') ||
				*p == L'-' || *p == L'_' || (*p == L' ' && !n.empty()))
				n += static_cast<char>(*p);
		while (!n.empty() && n.back() == ' ') n.pop_back();
		return n.substr(0, 40);
	}

	static void use_character(const std::string& name)
	{
		data::cfg["keyboard"]["character"] = name;
		save();
		reload_pending = true;   // main loop restarts the mode with the new character
	}

	static void do_import()
	{
		std::string name = pack_name();
		if (name.empty())
		{
			MessageBoxW(wnd, L"Isi nama karakter dulu (huruf, angka, spasi, - atau _).", L"Import karakter", MB_ICONWARNING);
			return;
		}
		if (GetFileAttributesA(("characters/" + name).c_str()) != INVALID_FILE_ATTRIBUTES &&
			MessageBoxW(wnd, L"Karakter dengan nama ini sudah ada. Timpa?", L"Import karakter", MB_YESNO | MB_ICONQUESTION) != IDYES)
			return;
		set_status(L"Mengimpor...");
		HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
		std::wstring err;
		int frames = 0;
		bool ok = character::import_pack(name, idle_path, frame_paths, err, frames);
		SetCursor(old);
		if (!ok)
		{
			set_status(L"Import gagal.");
			MessageBoxW(wnd, err.c_str(), L"Import karakter", MB_ICONERROR);
			return;
		}
		idle_path.clear();
		frame_paths.clear();
		SetWindowTextW(idle_label, L"(opsional) pose saat diam");
		SetWindowTextW(frames_label, L"boleh banyak file / GIF");
		data::cfg["keyboard"]["character"] = name;
		fill_combo();
		use_character(name);
		set_status(L"Karakter \"" + std::wstring(name.begin(), name.end()) + L"\" diimpor (" + std::to_wstring(frames) +
			L" frame mengetik) dan dipakai.");
	}

	static void on_command(int id, int code, HWND ctrl)
	{
		if (syncing) return;
		if (id >= ID_HOTKEY && id < ID_HOTKEY + SHORTCUTS)
		{
			if (code == EN_CHANGE)
			{
				Shortcut& s = shortcuts[id - ID_HOTKEY];
				data::cfg["hotkeys"][s.key] = from_hotkey(static_cast<WORD>(SendMessageW(ctrl, HKM_GETHOTKEY, 0, 0)));
				s.was_down = true;   // the keys are still down from typing the combination
				changed();
			}
			return;
		}
		switch (id)
		{
		case ID_CHAR:
			if (code == CBN_DROPDOWN)
				fill_combo();   // pick up packs copied into the folder meanwhile
			else if (code == CBN_SELCHANGE)
			{
				int sel = static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0));
				use_character(sel <= 0 || sel > static_cast<int>(packs.size()) ? "" : packs[sel - 1]);
				set_status(L"Karakter diganti.");
			}
			break;
		case ID_OPEN_FOLDER:
			CreateDirectoryA("characters", NULL);
			ShellExecuteW(wnd, L"open", L"characters", NULL, NULL, SW_SHOWNORMAL);
			break;
		case ID_PICK_IDLE:
		{
			std::vector<std::wstring> f;
			if (pick_files(false, f))
			{
				idle_path = f[0];
				SetWindowTextW(idle_label, file_name(idle_path).c_str());
			}
			break;
		}
		case ID_PICK_FRAMES:
			if (pick_files(true, frame_paths))
				SetWindowTextW(frames_label, frame_paths.size() == 1 ? file_name(frame_paths[0]).c_str()
					: (std::to_wstring(frame_paths.size()) + L" file dipilih").c_str());
			break;
		case ID_IMPORT:
			do_import();
			break;
		case ID_FLIP_H:
		case ID_FLIP_V:
			tf()[id == ID_FLIP_H ? "flip_h" : "flip_v"] = SendMessageW(ctrl, BM_GETCHECK, 0, 0) == BST_CHECKED;
			changed();
			break;
		case ID_RESET:
			run_action("reset");
			break;
		case ID_BUBBLE_ON:
			data::cfg["keyboard"]["bubble"]["enable"] = SendMessageW(ctrl, BM_GETCHECK, 0, 0) == BST_CHECKED;
			key_bubble::apply_config();
			changed();
			break;
		case ID_CLOSE:
			PostMessageW(wnd, WM_CLOSE, 0, 0);
			break;
		}
	}

	static void on_slider(HWND bar)
	{
		for (Slider& s : sliders)
		{
			if (s.bar != bar) continue;
			int v = static_cast<int>(SendMessageW(bar, TBM_GETPOS, 0, 0));
			s.value() = v;
			show_value(s, v);
			if (s.bubble)
			{
				key_bubble::apply_config();
				key_bubble::preview();
			}
			changed();
			return;
		}
	}

	static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
	{
		switch (msg)
		{
		case WM_COMMAND:
			on_command(LOWORD(wp), HIWORD(wp), reinterpret_cast<HWND>(lp));
			return 0;
		case WM_HSCROLL:
			if (!syncing && lp) on_slider(reinterpret_cast<HWND>(lp));
			return 0;
		case WM_CLOSE:
			if (dirty) save();
			DestroyWindow(h);
			return 0;
		case WM_DESTROY:
			wnd = status = combo = name_edit = idle_label = frames_label = flip_h = flip_v = bubble_on = NULL;
			for (Shortcut& s : shortcuts) s.ctrl = NULL;
			sliders.clear();
			return 0;
		}
		return DefWindowProcW(h, msg, wp, lp);
	}

	void open()
	{
		if (wnd)
		{
			ShowWindow(wnd, SW_RESTORE);
			SetForegroundWindow(wnd);
			return;
		}
		static bool registered = false;
		HINSTANCE inst = GetModuleHandleW(NULL);
		if (!registered)
		{
			INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_BAR_CLASSES | ICC_HOTKEY_CLASS | ICC_STANDARD_CLASSES };
			InitCommonControlsEx(&icc);
			NONCLIENTMETRICSW ncm;
			ncm.cbSize = sizeof(ncm);
			SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
			font = CreateFontIndirectW(&ncm.lfMessageFont);

			WNDCLASSEXW wc;
			ZeroMemory(&wc, sizeof wc);
			wc.cbSize = sizeof wc;
			wc.lpfnWndProc = proc;
			wc.hInstance = inst;
			wc.hCursor = LoadCursor(NULL, IDC_ARROW);
			wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
			wc.lpszClassName = CLASS_NAME;
			wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(101));
			RegisterClassExW(&wc);
			registered = true;
		}
		const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
		RECT r = { 0, 0, 780, 556 };
		AdjustWindowRect(&r, style, FALSE);
		wnd = CreateWindowExW(0, CLASS_NAME, L"Bongo Cat - Settings", style, CW_USEDEFAULT, CW_USEDEFAULT,
			r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
		if (!wnd) return;
		create_controls();
		ShowWindow(wnd, SW_SHOW);
		SetForegroundWindow(wnd);
	}
}
