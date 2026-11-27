#pragma once

// Speech bubble showing the keys being pressed (keyboard mode).
// Configured by config "keyboard" -> "bubble" (see data.cpp defaults).
namespace key_bubble
{
	void init();           // read config, reset state
	void apply_config();   // re-read config only (live changes from the settings window)
	void preview();        // show a sample bubble for a moment (while its settings are dragged)
	void draw();   // poll keys, update the text and draw the bubble (call once per frame)
}
