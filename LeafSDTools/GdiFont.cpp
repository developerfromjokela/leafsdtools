#include "stdafx.h"

#ifdef QY8XXX

#include "FontText.h"
#include "FontFile.h"

/*
	QY8XXX glyph backend: GWES GDI TrueType.

	The QY8 update image has GWES with the TrueType rasterizer. The built-in
	font is registered with AddFontMemResourceEx or written to the object store 
	and added with AddFontResourceW.

	Each glyph is drawn once, white on black into a 32-bit DIB section with
	ANTIALIASED_QUALITY.
*/

#define MAX_SIZES 8
#define MARGIN 2

typedef HANDLE (WINAPI *AddFontMemResourceEx_t)(PVOID, DWORD, PVOID, DWORD*);
typedef BOOL (WINAPI *RemoveFontMemResourceEx_t)(HANDLE);
typedef int (WINAPI *AddFontResourceW_t)(LPCWSTR);
typedef BOOL (WINAPI *RemoveFontResourceW_t)(LPCWSTR);

struct GdiFontSize {
	int px;
	HFONT font;
	int height;// tmHeight
};

static HMODULE g_hCoreModule = NULL;
static HANDLE g_hMemFont = NULL;
static BYTE* g_ttfCopy = NULL;
static bool g_fileFont = false;
static HDC g_hDC = NULL;
static HBITMAP g_hBitmap = NULL;
static HGDIOBJ g_hOldBitmap = NULL;
static DWORD* g_bits = NULL;
static int g_bw = 0, g_bh = 0;
static GdiFontSize s_sizes[MAX_SIZES];
static int s_numSizes = 0;

static bool EnsureBitmap(int w, int h) {
	if (g_hBitmap && w <= g_bw && h <= g_bh) return true;
	if (w < g_bw) w = g_bw;
	if (h < g_bh) h = g_bh;
	if (g_hBitmap) {
		SelectObject(g_hDC, g_hOldBitmap);
		DeleteObject(g_hBitmap);
		g_hBitmap = NULL;
	}
	BITMAPINFO bi;
	memset(&bi, 0, sizeof(bi));
	bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bi.bmiHeader.biWidth = w;
	bi.bmiHeader.biHeight = -h;   // top-down
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	void* bits = NULL;
	g_hBitmap = CreateDIBSection(g_hDC, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
	if (!g_hBitmap || !bits) {
		g_hBitmap = NULL;
		g_bits = NULL;
		return false;
	}
	g_hOldBitmap = SelectObject(g_hDC, g_hBitmap);
	g_bits = (DWORD*)bits;
	g_bw = w;
	g_bh = h;
	return true;
}

bool FTB_Init(char* status, int statusLen) {
	const BYTE* ttf;
	DWORD size;
	if (!FontFile_Get(&ttf, &size)) {
		strncpy(status, "font missing", statusLen);
		return false;
	}

	g_hCoreModule = LoadLibraryW(L"coredll.dll");
	AddFontMemResourceEx_t addMem = g_hCoreModule ? (AddFontMemResourceEx_t)GetProcAddressW(g_hCoreModule, L"AddFontMemResourceEx") : NULL;
	AddFontResourceW_t addFile = g_hCoreModule ? (AddFontResourceW_t)GetProcAddressW(g_hCoreModule, L"AddFontResourceW") : NULL;

	const char* loadMethod = NULL;
	if (addMem) {
		// GWES may keep using the memory, so it stays allocated.
		g_ttfCopy = (BYTE*)malloc(size);
		if (g_ttfCopy) {
			memcpy(g_ttfCopy, ttf, size);
			DWORD count = 0;
			g_hMemFont = addMem(g_ttfCopy, size, NULL, &count);
			if (g_hMemFont) {
				loadMethod = "FontMem";
			} else {
				free(g_ttfCopy); g_ttfCopy = NULL;
			}
		}
	}
	if (!loadMethod && addFile && FontFile_Write() && addFile(FONT_FILE) > 0) {
		g_fileFont = true;
		loadMethod = "FontRes";
	}
	if (!loadMethod) {
		_snprintf(status, statusLen, "font reg failed (%lu)", (unsigned long)GetLastError());
		return false;
	}

	g_hDC = CreateCompatibleDC(NULL);
	if (!g_hDC || !EnsureBitmap(64, 64)) {
		_snprintf(status, statusLen, "GDI DC/DIB failed (%lu)", (unsigned long)GetLastError());
		return false;
	}
	SetBkMode(g_hDC, OPAQUE);
	SetBkColor(g_hDC, RGB(0, 0, 0));
	SetTextColor(g_hDC, RGB(255, 255, 255));
	SetTextAlign(g_hDC, TA_TOP | TA_LEFT);
	// debug
	_snprintf(status, statusLen, "GDI %s", loadMethod);
	return true;
}

static GdiFontSize* GetSize(int px) {
	for (int i = 0; i < s_numSizes; i++)
		if (s_sizes[i].px == px) return s_sizes[i].font ? &s_sizes[i] : NULL;
	if (s_numSizes >= MAX_SIZES) return NULL;

	GdiFontSize* fs = &s_sizes[s_numSizes++];
	memset(fs, 0, sizeof(*fs));
	fs->px = px;

	LOGFONTW lf;
	memset(&lf, 0, sizeof(lf));
	lf.lfHeight = px;
	lf.lfWeight = FW_NORMAL;
	lf.lfCharSet = DEFAULT_CHARSET;
	lf.lfOutPrecision = OUT_DEFAULT_PRECIS;
	lf.lfClipPrecision = CLIP_DEFAULT_PRECIS;
	lf.lfQuality = ANTIALIASED_QUALITY;
	lf.lfPitchAndFamily = DEFAULT_PITCH;
	wcscpy(lf.lfFaceName, FONT_FACE);
	fs->font = CreateFontIndirectW(&lf);
	if (!fs->font) return NULL;

	HGDIOBJ old = SelectObject(g_hDC, fs->font);
	TEXTMETRICW tm;
	if (GetTextMetricsW(g_hDC, &tm)) fs->height = tm.tmHeight;
	else fs->height = px;
	SelectObject(g_hDC, old);
	return fs;
}

bool FTB_Render(BYTE c, int pxHeight, FTRawGlyph* out) {
	memset(out, 0, sizeof(*out));
	if (!g_hDC) return false;
	GdiFontSize* fs = GetSize(pxHeight);
	if (!fs) return false;

	WCHAR ch = (WCHAR)c;
	HGDIOBJ old = SelectObject(g_hDC, fs->font);

	ABC abc;
	if (!GetCharABCWidths(g_hDC, ch, ch, &abc)) {
		SIZE sz;
		if (!GetTextExtentExPointW(g_hDC, &ch, 1, 0, NULL, NULL, &sz)) {
			SelectObject(g_hDC, old);
			return false;
		}
		abc.abcA = 0;
		abc.abcB = sz.cx;
		abc.abcC = 0;
	}
	out->advance = abc.abcA + (int)abc.abcB + abc.abcC;

	if (ch == ' ' || abc.abcB == 0) {
		SelectObject(g_hDC, old);
		return true;
	}

	int w = (int)abc.abcB + 2 * MARGIN;
	int h = fs->height;
	if (!EnsureBitmap(w, h)) {
		SelectObject(g_hDC, old);
		return false;
	}
	RECT rc = { 0, 0, w, h };
	ExtTextOutW(g_hDC, MARGIN - abc.abcA, 0, ETO_OPAQUE | ETO_CLIPPED, &rc, &ch, 1, NULL);

	BYTE* cell = (BYTE*)malloc(w * h);
	if (cell) {
		for (int y = 0; y < h; y++) {
			const DWORD* row = g_bits + y * g_bw;
			for (int x = 0; x < w; x++)
				cell[y * w + x] = (BYTE)((row[x] >> 8) & 0xFF);   // green
		}
	}
	SelectObject(g_hDC, old);
	if (!cell) return false;

	out->cell = cell;
	out->cellW = w;
	out->cellH = h;
	out->cellX = abc.abcA - MARGIN;
	return true;
}

// Tear down setup and font resource
void FTB_Shutdown() {
	for (int i = 0; i < s_numSizes; i++)
		if (s_sizes[i].font) DeleteObject(s_sizes[i].font);
	s_numSizes = 0;
	if (g_hBitmap) {
		SelectObject(g_hDC, g_hOldBitmap);
		DeleteObject(g_hBitmap);
		g_hBitmap = NULL;
	}
	if (g_hDC) DeleteDC(g_hDC);
	g_hDC = NULL;
	if (g_hMemFont && g_hCoreModule) {
		RemoveFontMemResourceEx_t rem = (RemoveFontMemResourceEx_t)GetProcAddressW(g_hCoreModule, L"RemoveFontMemResourceEx");
		if (rem) rem(g_hMemFont);
	}
	g_hMemFont = NULL;
	if (g_fileFont && g_hCoreModule) {
		RemoveFontResourceW_t rem = (RemoveFontResourceW_t)GetProcAddressW(g_hCoreModule, L"RemoveFontResourceW");
		if (rem) rem(FONT_FILE);
		DeleteFileW(FONT_FILE);
	}
	g_fileFont = false;
	if (g_ttfCopy) free(g_ttfCopy);
	g_ttfCopy = NULL;
	if (g_hCoreModule) FreeLibrary(g_hCoreModule);
	g_hCoreModule = NULL;
}

#endif // QY8XXX
