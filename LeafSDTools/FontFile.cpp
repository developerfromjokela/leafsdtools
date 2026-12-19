#include "stdafx.h"
#include "FontFile.h"
#include "resource.h"

bool FontFile_Get(const BYTE** data, DWORD* size) {
	HMODULE module = GetModuleHandleW(NULL);
	HRSRC res = FindResourceW(module, MAKEINTRESOURCEW(IDR_FONT_TTF), RT_RCDATA);
	if (!res)
		return false;

	*data = (const BYTE*)LockResource(LoadResource(module, res));
	*size = SizeofResource(module, res);
	return *data != NULL && *size > 0;
}

bool FontFile_Write() {
	const BYTE* data;
	DWORD size, written = 0;
	if (!FontFile_Get(&data, &size))
		return false;

	HANDLE file = CreateFileW(FONT_FILE, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;

	WriteFile(file, data, size, &written, NULL);
	CloseHandle(file);
	return written == size;
}
