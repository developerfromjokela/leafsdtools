#include "stdafx.h"
#include "FontText.h"

/*
    Common text layer shared by QY7 and 8
*/

extern DWORD g_xPos, g_yPos, g_maxX, g_maxY, g_width, g_height;
extern DWORD g_charWidth, g_charHeight, g_offsetX, g_offsetY, g_background;
extern DWORD surfaceHandles[];

#define MAX_SCALE 4
#define LINE_PX(s) (22 * (s))
#define FONT_PX(s) (20 * (s))
#define PAD(s)     ((LINE_PX(s) - FONT_PX(s)) / 2)   // font cell centred in the line

struct FTGlyph {
	BYTE state;       // 0 = not rendered yet, 1 = ok,	 2 = failed
	short cellX, cellW, cellH, advance;
	short inkBottom;  // first row below the lowest drawn pixel
	BYTE* cell;
};

static FTGlyph g_glyphs[MAX_SCALE][256];
static bool g_isReady = false;
static char g_statusTxt[200] = "not init";

static int ClampScale(int scale) {
	return scale < 1 ? 1 : scale > MAX_SCALE ? MAX_SCALE : scale;
}

static FTGlyph* Glyph(BYTE c, int scale) {
	if (c < 0x20) c = ' ';
	FTGlyph* g = &g_glyphs[ClampScale(scale) - 1][c];
	if (g->state == 0) {
		FTRawGlyph raw;
		g->state = FTB_Render(c, FONT_PX(ClampScale(scale)), &raw) ? 1 : 2;
		if (g->state == 2) {
			free(raw.cell);
		} else {
			g->cellX = (short)raw.cellX;
			g->cellW = (short)raw.cellW;
			g->cellH = (short)raw.cellH;
			g->advance = (short)raw.advance;
			g->cell = raw.cell;
			for (int i = raw.cellW * raw.cellH - 1; i >= 0 && raw.cell; i--)
				if (raw.cell[i]) { g->inkBottom = (short)(i / raw.cellW + 1); break; }
		}
	}
	if (g->state == 2)
		return c != '?' ? Glyph('?', scale) : NULL;
	return g;
}

static int Advance(BYTE c, int scale) {
	FTGlyph* g = Glyph(c, scale);
	return g ? g->advance : (int)g_charWidth * ClampScale(scale);
}

bool FT_Init() {
	if (g_isReady) return true;
	char st[100];
	g_isReady = FTB_Init(st, sizeof(st));
	if (g_isReady) {
		// Render the console size now, while no surface is locked, and check it.
		for (int c = ' '; c < 0x7F; c++) Glyph((BYTE)c, 1);
		FTGlyph* a = &g_glyphs[0]['A'];
		if (a->state != 1 || a->advance <= 0 || !a->cell) {
			strcat(st, ", test failed");
			FT_Shutdown();
		}
	}

	_snprintf(g_statusTxt, sizeof(g_statusTxt) - 1, g_isReady ? "TTF %s" : "TTF fallback %s", st);
	return g_isReady;
}

void FT_Shutdown() {
	for (int s = 0; s < MAX_SCALE; s++)
		for (int c = 0; c < 256; c++)
			free(g_glyphs[s][c].cell);
	memset(g_glyphs, 0, sizeof(g_glyphs));
	FTB_Shutdown();
	g_isReady = false;
}

bool FT_Ready() { return g_isReady; }

const char* FT_Status() { return g_statusTxt; }

void FT_Prepare(const char* text, int scale) {
	if (!g_isReady || !text) return;
	for (; *text; text++) Glyph((BYTE)*text, scale);
}

int FT_TextWidth(const char* text, int scale) {
	int w = 0;
	for (; *text; text++) w += Advance((BYTE)*text, scale);
	return w;
}

static inline WORD Blend565(WORD d, WORD s, int a) {
	if (a >= 255) return s;
	int dr = d >> 11, dg = (d >> 5) & 63, db = d & 31;
	dr += (((s >> 11) - dr) * a + 127) / 255;
	dg += ((((s >> 5) & 63) - dg) * a + 127) / 255;
	db += (((s & 31) - db) * a + 127) / 255;
	return (WORD)((dr << 11) | (dg << 5) | db);
}

// Draws a glyph with its pen at penX on the line starting at lineTop,
// only in columns clipL <= x < clipR.
static void Blit(const FTGlyph* g, int penX, int lineTop, WORD color, int scale,
                 WORD* pixels, int clipL = 0, int clipR = 0x7FFF) {
	if (!g || !g->cell) return;
	if (clipL < 0) clipL = 0;
	if (clipR > (int)g_width) clipR = (int)g_width;
	int x0 = penX + g->cellX;
	int y0 = lineTop + PAD(scale);
	for (int y = 0; y < g->cellH; y++) {
		int py = y0 + y;
		if (py < 0 || py >= (int)g_height) continue;
		const BYTE* src = g->cell + y * g->cellW;
		WORD* dst = pixels + py * g_width;
		for (int x = 0; x < g->cellW; x++) {
			int px = x0 + x;
			if (src[x] && px >= clipL && px < clipR)
				dst[px] = Blend565(dst[px], color, src[x]);
		}
	}
}

int FT_DrawText(const char* text, int x, int y, WORD color, int scale,
                WORD* pixels, int width, int height) {
	int pen = x;
	for (; *text; text++) {
		FTGlyph* g = Glyph((BYTE)*text, scale);
		Blit(g, pen, y, color, scale, pixels);
		pen += g ? g->advance : (int)g_charWidth * ClampScale(scale);
	}
	return pen - x;
}

/*
	Console text, the proportional version of the cell grid in
	RenderStringWithScale(). g_xPos/g_yPos stay in cells for the rest of the
	program; ttfX keeps the exact pixel position as long as nobody moves g_xPos.
*/
static int ttfX = 0;
static DWORD ttfCol = 0xFFFFFFFF;

// Rows reached by the last scaled (title) line. Callers leave blank lines
// sized for the bitmap font, whose capitals end at row 17 of 22; this font
// reaches lower, so the next text is moved below the title's glyphs.
static int bigRow = -1;
static int bigEnd = 0;

static WORD* pixels = NULL;   // console surface while locked

static bool Lock() {
	DWORD p;
	pixels = LockSurfaceAlt(surfaceHandles[0], &p) == 0 ? (WORD*)p : NULL;
	return pixels != NULL;
}

static void Unlock() {
	if (pixels) UnlockSurface(surfaceHandles[0]);
	pixels = NULL;
}

// Moves the console to row (scrolling at the bottom) and the line start.
static bool GoToRow(DWORD row) {
	ttfX = 0;
	g_yPos = row;
	if (g_yPos < g_maxY) return true;
	g_yPos = g_maxY - 1;
	Unlock();
	ScrollScreen();
	return Lock();
}

int FT_RenderConsole(const BYTE* str, int scale) {
	scale = ClampScale(scale);
	int cellW = (int)g_charWidth * scale;
	int limit = ((int)g_maxX - 1) * (int)g_charWidth;   // same right edge as the cell grid
	if (limit < cellW) limit = cellW;
	if (g_xPos != ttfCol) ttfX = (int)g_xPos * cellW;
	bool plain = (scale == 1);   // scale 1: word wrap, and replaces what was there
	bool atWordStart = true;
	FTGlyph* prev = NULL;
	int prevX = 0, prevY = -1;

	FT_Prepare((const char*)str, scale);   // rasterize before locking
	if (!Lock()) {
		LogError(L"FT_RenderConsole: LockSurfaceAlt failed", 0);
		return -1;
	}

	for (; *str; str++) {
		BYTE c = *str;
		if (c == '\r' || c == '\n') {
			if (c == '\r') ttfX = 0;
			else if (!GoToRow(g_yPos + 1)) return -1;
			atWordStart = true;
			continue;
		}

		if (plain && c != ' ' && atWordStart && ttfX > 0) {
			int wordW = 0;
			for (const BYTE* p = str; *p > ' '; p++) wordW += Advance(*p, scale);
			if (ttfX + wordW > limit && wordW <= limit && !GoToRow(g_yPos + 1)) return -1;
		}

		FTGlyph* g = Glyph(c, scale);
		int adv = g ? g->advance : cellW;
		if (ttfX > 0 && ttfX + adv > limit && !GoToRow(g_yPos + 1)) return -1;
		atWordStart = (c == ' ');
		if (plain && c == ' ' && ttfX == 0) continue;   // no leading space on a wrapped line

		if (bigRow >= 0 && (int)g_yPos < bigRow) bigRow = -1;   // screen was reset
		if (bigRow >= 0 && (int)g_yPos > bigRow && (int)g_yPos < bigEnd) {
			int x = ttfX;
			bigRow = -1;
			if (!GoToRow(bigEnd)) return -1;
			ttfX = x;
		}
		if (scale > 1 && g && g->cell && c != ' ') {
			int end = (int)g_yPos + (PAD(scale) + g->inkBottom + (int)g_charHeight - 1) / (int)g_charHeight;
			if (bigRow != (int)g_yPos) bigEnd = end;
			else if (end > bigEnd) bigEnd = end;
			bigRow = (int)g_yPos;
		}

		int x = ttfX + (int)g_offsetX;
		int y = (int)g_yPos * (int)g_charHeight + (int)g_offsetY;
		if (plain) {
			// Clear the cell, then redraw the part of the previous glyph reaching into it.
			for (int py = y < 0 ? 0 : y; py < y + LINE_PX(scale) && py < (int)g_height; py++)
				for (int px = x < 0 ? 0 : x; px < x + adv && px < (int)g_width; px++)
					pixels[py * g_width + px] = (WORD)g_background;
			if (prevY == y) Blit(prev, prevX, y, 0xFFFF, scale, pixels, x, x + adv);
		}
		Blit(g, x, y, 0xFFFF, scale, pixels);
		prev = g;
		prevX = x;
		prevY = y;
		ttfX += adv;
	}
	Unlock();

	g_xPos = (DWORD)((ttfX + cellW - 1) / cellW);
	ttfCol = g_xPos;
	return 0;
}
