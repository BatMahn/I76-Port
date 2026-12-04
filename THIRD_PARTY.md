# Third-party components

The port's own source is GPL-2.0-or-later (LICENSE). It includes no third-party code; the Smacker decoder
(`src/smk.c`) is the port's own, shared with the MechWarrior 2 port.

| Component | Use | Licence |
|-----------|-----|---------|
| SDL3 3.2 or newer (system library; `libSDL3.so.0` / `SDL3.dll` / `libSDL3.0.dylib` shipped beside the game in the release builds) | window, keyboard, audio output, showing the picture | zlib |

SDL3: Copyright (C) 1997-2026 Sam Lantinga and contributors, https://libsdl.org. The release builds carry SDL's
licence text beside the library as `LICENSE-SDL3.txt`.

Interstate '76's own data (archives, missions, cutscenes) is read from your copy of the game and is not included.
Interstate '76 is a trademark of Activision.
