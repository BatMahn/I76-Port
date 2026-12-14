# Third-party components

The port's own source is GPL-2.0-or-later (LICENSE). The only third-party code in the tree is in `third_party/`:
miniaudio and stb_vorbis, unmodified, used only to decode the music rips (FLAC, MP3, Ogg Vorbis, and WAVs the port's
own reader does not take); `src/musicdec.c` is the one file that includes them. The Smacker decoder (`src/smk.c`) is
the port's own, shared with the MechWarrior 2 port, and so are the cutscene looks (`src/vidfx.c`, from the MechWarrior 2
port's src/vidfx.c - the same owner and licence).

| Component | Use | Licence |
|-----------|-----|---------|
| miniaudio 0.11.26 (`third_party/miniaudio/miniaudio.h`, single-file; built into the game and `i76sim`) | decoding the music's FLAC, MP3 and WAV rips (its dr_flac, dr_mp3, dr_wav) and, through stb_vorbis, Ogg Vorbis; its decoders only - no audio devices, engine or threads (`MA_NO_DEVICE_IO`, `MA_NO_ENGINE`, ... in `src/musicdec.c`) | public domain (Unlicense) or MIT No Attribution, either |
| stb_vorbis 1.25 (`third_party/stb_vorbis/stb_vorbis.c`; built in) | decoding Ogg Vorbis music rips (for miniaudio) | public domain (Unlicense) or MIT, either |
| SDL3 3.2 or newer (system library; `libSDL3.so.0` / `SDL3.dll` / `libSDL3.0.dylib` shipped beside the game in the release builds) | window, keyboard, audio output, showing the picture | zlib |

SDL3: Copyright (C) 1997-2026 Sam Lantinga and contributors, https://libsdl.org. The release builds carry SDL's
licence text beside the library as `LICENSE-SDL3.txt`.

miniaudio: David Reid, https://github.com/mackron/miniaudio - fetched from
`https://raw.githubusercontent.com/mackron/miniaudio/master/miniaudio.h` (and the repository's two-line `miniaudio.c`,
kept for reference; the port builds the implementation in `src/musicdec.c` instead, with stb_vorbis) on 2026-12-10;
SHA-256 `6b376c7fbb1352ba1e0e432ab66069b335ea9405e45cb6c30b97ef0f3c9c3e0e` (miniaudio.h),
`ab1984bb9804ffd7b0303813595d0b345a8a86c34da1daffc353a14b34102a65` (miniaudio.c). Its licence, as at the end of
miniaudio.h:

```
This software is available as a choice of the following licenses. Choose
whichever you prefer.

===============================================================================
ALTERNATIVE 1 - Public Domain (www.unlicense.org)
===============================================================================
This is free and unencumbered software released into the public domain.

Anyone is free to copy, modify, publish, use, compile, sell, or distribute this
software, either in source code form or as a compiled binary, for any purpose,
commercial or non-commercial, and by any means.

In jurisdictions that recognize copyright laws, the author or authors of this
software dedicate any and all copyright interest in the software to the public
domain. We make this dedication for the benefit of the public at large and to
the detriment of our heirs and successors. We intend this dedication to be an
overt act of relinquishment in perpetuity of all present and future rights to
this software under copyright law.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

For more information, please refer to <http://unlicense.org/>

===============================================================================
ALTERNATIVE 2 - MIT No Attribution
===============================================================================
Copyright 2026 David Reid

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

stb_vorbis: Sean Barrett and contributors, https://github.com/nothings/stb - fetched from
`https://raw.githubusercontent.com/nothings/stb/master/stb_vorbis.c` on 2026-12-10; SHA-256
`97a8febc738e6a29fafc8d8bc557c7f17ad3db7ba6544485f59395cc6008b764`. The port uses it under its public-domain
alternative. Its licence, as at the end of stb_vorbis.c:

```
------------------------------------------------------------------------------
This software is available under 2 licenses -- choose whichever you prefer.
------------------------------------------------------------------------------
ALTERNATIVE A - MIT License
Copyright (c) 2017 Sean Barrett
Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:
The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.
THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
------------------------------------------------------------------------------
ALTERNATIVE B - Public Domain (www.unlicense.org)
This is free and unencumbered software released into the public domain.
Anyone is free to copy, modify, publish, use, compile, sell, or distribute this
software, either in source code form or as a compiled binary, for any purpose,
commercial or non-commercial, and by any means.
In jurisdictions that recognize copyright laws, the author or authors of this
software dedicate any and all copyright interest in the software to the public
domain. We make this dedication for the benefit of the public at large and to
the detriment of our heirs and successors. We intend this dedication to be an
overt act of relinquishment in perpetuity of all present and future rights to
this software under copyright law.
THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
------------------------------------------------------------------------------
```

Interstate '76's own data (archives, missions, cutscenes) is read from your copy of the game and is not included.
Interstate '76 is a trademark of Activision.
