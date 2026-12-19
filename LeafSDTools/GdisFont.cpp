#include "stdafx.h"

#ifndef QY8XXX

#include "FontText.h"
#include "FontFile.h"

/*
	the GDIS font engine in gdisubdrv.dll.

	This is the same path the stock AppLaunch.dll (CScreen) uses to draw its
	boot/error text

	GDIS methods used

	  40  FontEngineInit()
	  41  FontEngineDeinit()
	  42  CreateFontCache(desc*, &hCache)
	  45  CreateFont(LOGFONTW*, path, hCache, &hFontSurface) -> hFont
	  46  CacheChar(hFont, ch, hCmdSurf, GLYPHINFO*, color) -> BOOL
	  47  GetABCWidth(hFont, ch, hCmdSurf, ABC*, color) -> HRESULT
	   4  DestroySurface(surface)
	  50  ReleaseFont(hFont)
	  51  ReleaseFontCache(hCache)
	  12  LockSurfaceRange(surf, offset, size, flags, &ptr)
	  13  UnlockSurface(surface)
*/

extern int g_GDISAPI;

#define GDIS_FN(type, n) ((type)((g_GDISAPI << 8 | (n)) * -2 + -0x1ff))

typedef int  (*GdisFontEngineInit_t)(void);
typedef int  (*GdisCreateFontCache_t)(DWORD* desc, DWORD* hCache);
typedef DWORD (*GdisCreateFont_t)(LOGFONTW* lf, const WCHAR* path, DWORD hCache, DWORD* hFontSurface);
typedef BOOL (*GdisCacheChar_t)(DWORD hFont, DWORD ch, DWORD hCmdSurf, DWORD* glyphInfo, DWORD color);
typedef int  (*GdisGetABCWidth_t)(DWORD hFont, DWORD ch, DWORD hCmdSurf, int* abc, DWORD color);
typedef int  (*GdisRelease_t)(DWORD h);
typedef int  (*GdisLockRange_t)(DWORD surface, DWORD offset, DWORD size, DWORD flags, DWORD* output);
typedef int  (*GdisUnlock_t)(DWORD surface);

#define FOURCC_P1 0x3150
#define FOURCC_A4 0x3441
#define FOURCC_A8 0x3841

#define MAX_SIZES 8

// GDIS text is too thin, make it a bit bolder
#define BOLDING_FACTOR 160

struct GdisFontSize {
	int px;
	DWORD hCache;
	DWORD hFont;
	DWORD hSurface;
	int cell;
};

static GdisFontSize g_fontSizes[MAX_SIZES];
static int g_numSizes = 0;
static bool g_engineInit = false;

static void Log(const WCHAR* fmt, DWORD a, DWORD b) {
	WCHAR msg[160];
	wsprintf(msg, fmt, a, b);
	LogError(msg, 0);
}

bool FTB_Init(char* status, int statusLen) {
	if (g_GDISAPI == 0 || g_GDISAPI == -1) {
		strncpy(status, "GDIS not available", statusLen);
		return false;
	}
	if (!FontFile_Write()) {
		_snprintf(status, statusLen, "font file write failed (%lu)", (unsigned long)GetLastError());
		return false;
	}

	int hr = GDIS_FN(GdisFontEngineInit_t, 40)();
	if (hr < 0) {
		_snprintf(status, statusLen, "GDIS font engine init 0x%08X", hr);
		return false;
	}
	g_engineInit = true;

	_snprintf(status, statusLen, "GDIS font engine");
	return true;
}

static GdisFontSize* GetSize(int px) {
	for (int i = 0; i < g_numSizes; i++)
		if (g_fontSizes[i].px == px) return g_fontSizes[i].hFont ? &g_fontSizes[i] : NULL;
	if (g_numSizes >= MAX_SIZES) return NULL;

	GdisFontSize* fs = &g_fontSizes[g_numSizes++];
	memset(fs, 0, sizeof(*fs));
	fs->px = px;

	// Cache descriptor (32 bytes)
	//   +0 size, +4 cell size, +8 slots (<= 0xFFFF), +12 format,
	//   +16 bits per pixel, +20 1, +24 0, +28 unique id.
	DWORD desc[8];
	fs->cell = (px + 15) & ~15;
	desc[0] = 32;
	desc[1] = fs->cell;
	desc[2] = (px <= 24) ? 128 : 64;
	desc[3] = FOURCC_A8;
	desc[4] = 8;
	desc[5] = 1;
	desc[6] = 0;
	desc[7] = GetTickCount() ^ (px << 24);
	int hr = GDIS_FN(GdisCreateFontCache_t, 42)(desc, &fs->hCache);
	if (hr < 0 || fs->hCache == 0) {
		Log(L"GDIS CreateFontCache(%d) failed: 0x%08X", px, hr);
		fs->hCache = 0;
		return NULL;
	}

	LOGFONTW lf;
	memset(&lf, 0, sizeof(lf));
	lf.lfHeight = px;
	lf.lfWeight = FW_NORMAL;
	lf.lfCharSet = DEFAULT_CHARSET;
	lf.lfQuality = ANTIALIASED_QUALITY;
	wcscpy(lf.lfFaceName, FONT_FACE);

	fs->hFont = GDIS_FN(GdisCreateFont_t, 45)(&lf, FONT_FILE, fs->hCache, &fs->hSurface);
	if (fs->hFont == 0 || fs->hSurface == 0) {
		Log(L"GDIS CreateFont(%d) failed: %d", px, GetLastError());
		GDIS_FN(GdisRelease_t, 51)(fs->hCache);
		fs->hCache = 0;
		fs->hFont = 0;
		return NULL;
	}
	return fs;
}

bool FTB_Render(BYTE c, int pxHeight, FTRawGlyph* out) {
	memset(out, 0, sizeof(*out));
	if (!g_engineInit) return false;
	GdisFontSize* fs = GetSize(pxHeight);
	if (!fs) return false;

	WCHAR ch = (WCHAR)c;

	// ABC widths, 3 ints like Win32 ABC (0x3A7AF72).
	int abc[3] = { 0, 0, 0 };
	int hr = GDIS_FN(GdisGetABCWidth_t, 47)(fs->hFont, ch, 0, abc, 0);
	if (hr != 0) return false;
	out->cellX = abc[0];
	out->advance = abc[0] + abc[1] + abc[2];

	if (ch == ' ' || abc[1] == 0) return true;   // nothing to draw

	// GLYPHINFO: format, stride, width, height, slot bytes, offset in surface.
	DWORD gi[6] = { 0, 0, 0, 0, 0, 0 };
	if (!GDIS_FN(GdisCacheChar_t, 46)(fs->hFont, ch, 0, gi, 0)) return false;
	if (gi[0] != FOURCC_A8 || gi[2] == 0 || gi[3] == 0 || gi[1] < gi[2] || gi[2] > 256 || gi[3] > 256)
		return false;

	DWORD base = 0;
	hr = GDIS_FN(GdisLockRange_t, 12)(fs->hSurface, gi[5], gi[4], 0, &base);
	if (hr < 0 || base == 0) return false;

	int gw = (int)gi[2], h = (int)gi[3];
	int w = gw + 1;
	BYTE* cell = (BYTE*)malloc(w * h);
	if (cell) {
		const BYTE* src = (const BYTE*)(base + gi[5]);
		for (int y = 0; y < h; y++) {
			const BYTE* row = src + y * gi[1];
			for (int x = 0; x < w; x++) {
				int a = (x < gw) ? row[x] : 0;
				if (x > 0) a += (row[x - 1] * BOLDING_FACTOR) >> 8;
				cell[y * w + x] = (BYTE)(a > 255 ? 255 : a);
			}
		}
	}
	GDIS_FN(GdisUnlock_t, 13)(fs->hSurface);
	if (!cell) return false;

	out->cell = cell;
	out->cellW = w;
	out->cellH = h;
	return true;
}

// Tear down setup and font resource
void FTB_Shutdown() {
	// Same order as AppLaunch CScreen cleanup
	for (int i = 0; i < g_numSizes; i++) {
		if (g_fontSizes[i].hSurface) GDIS_FN(GdisRelease_t, 4)(g_fontSizes[i].hSurface);
		if (g_fontSizes[i].hFont) GDIS_FN(GdisRelease_t, 50)(g_fontSizes[i].hFont);
		if (g_fontSizes[i].hCache) GDIS_FN(GdisRelease_t, 51)(g_fontSizes[i].hCache);
	}
	g_numSizes = 0;
	if (g_engineInit) GDIS_FN(GdisFontEngineInit_t, 41)();
	g_engineInit = false;
	DeleteFileW(FONT_FILE);
}

#endif // !QY8XXX
