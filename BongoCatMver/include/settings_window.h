#pragma once

// Settings window (native Win32, runs on the main thread: SFML's event loop
// dispatches its messages) plus the global shortcuts for the character transform.
// Every change applies live and is saved to config.json shortly after.
namespace settings
{
	void open();          // show the window, or bring it to the front
	void tick();          // once per frame: global shortcuts, delayed save
	bool take_reload();   // true once after a change that needs the mode restarted (character switch)
}
