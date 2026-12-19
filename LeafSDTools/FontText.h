#ifndef FONTTEXT_H
#define FONTTEXT_H

// Debug log
#define DEBUG_FONT 0

struct FTRawGlyph {
	int cellX;
	int cellW, cellH;
	int advance;
	BYTE* cell;
};

bool FTB_Init(char* status, int statusLen);
bool FTB_Render(BYTE c, int pxHeight, FTRawGlyph* out);
void FTB_Shutdown();

bool FT_Init();
void FT_Shutdown();

// Rasterizes the glyphs of text
void FT_Prepare(const char* text, int scale);
bool FT_Ready();
const char* FT_Status();

int FT_TextWidth(const char* text, int scale);
int FT_DrawText(const char* text, int x, int y, WORD color, int scale,
                WORD* pixels, int width, int height);
int FT_RenderConsole(const BYTE* str, int scale);

#endif
