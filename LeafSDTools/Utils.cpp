#include "stdafx.h"
#include "Utils.h"


char* wchar_to_ascii(const wchar_t* wchar_str) {
    if (!wchar_str) return NULL;

    // Get required buffer size (in bytes) for the converted string
    int size_needed = WideCharToMultiByte(CP_ACP, 0, wchar_str, -1, NULL, 0, NULL, NULL);
    if (size_needed == 0) return NULL; // Error handling

    // Allocate buffer for char string
    char* ascii_str = new char[size_needed];
    if (!ascii_str) return NULL; // Check allocation failure

    // Perform the conversion, replacing unmappable characters with '?'
    WideCharToMultiByte(CP_ACP, 0, wchar_str, -1, ascii_str, size_needed, "?", NULL);

    return ascii_str;
}