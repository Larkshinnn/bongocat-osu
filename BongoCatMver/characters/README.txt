Character packs for keyboard mode (mode 2)
==========================================

Each folder here is one character:

    characters/<name>/idle.png      pose with no key held
    characters/<name>/type_0.png    typing frames: every key press shows a random one
    characters/<name>/type_1.png    (as many as you like, up to type_63.png)
    ...

The easiest way to add one is the settings window (Ctrl+Alt+S, right click on
the cat window, or "BongoCatMver.exe --settings"): fill in a name, pick an idle
image and one or more typing frames (PNG, JPG, BMP or GIF; every frame of a GIF
is used), then press Import. Frames are aligned bottom-centre and cropped to
the visible area automatically. Folders copied here by hand also show up in
the list.

Transparent PNG/GIF frames work best. The character is fitted below the speech
bubble; move, scale, rotate or flip it in the settings (the bubble stays put).
