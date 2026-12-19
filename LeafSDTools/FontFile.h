#ifndef FONTFILE_H
#define FONTFILE_H

/*
	The TrueType font (DFHei-Nissan-P) is built into the executable as an RCDATA resource, see LeafSDTools.rc.
	ROM does not have space to hold ttf as TOC file.
*/

#define FONT_FACE L"DFHei-Nissan-P-0416"
#define FONT_FILE L"\\leafsdtools.ttf"   // copy for APIs that need a path

bool FontFile_Get(const BYTE** data, DWORD* size);

bool FontFile_Write();

#endif
