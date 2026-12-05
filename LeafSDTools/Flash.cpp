#include "stdafx.h"
#include "Flash.h"


/*

  SD Card handling functions

*/

int ChangeSDLock(LPCWSTR disk, BYTE* pin, int command) {
	if (pin == NULL)
		return false;
    int result = 0xbad32;


    HANDLE hDevice = CreateFileW(disk,GENERIC_READ,FILE_SHARE_READ | FILE_SHARE_WRITE,NULL,OPEN_EXISTING,0,NULL);
    if (hDevice != INVALID_HANDLE_VALUE) {
		DWORD bytesReturned = 0;
        DWORD ioctlCode = (command == 0) ? 0x80032020 : 0x80032014;

        result = DeviceIoControl(hDevice, ioctlCode, pin, 0x10, NULL, 0, &bytesReturned, NULL);

        CloseHandle(hDevice);
    }

    return result;
}

int CheckMountStatus(WORD command) {
    HANDLE hDevice = INVALID_HANDLE_VALUE;
    BOOL success = FALSE;
    DWORD result = 0xFFFFFFFF;
    DWORD output = 0;
    DWORD bytesReturned = 0;

    // Open device handle for SDC1: (SDC = SD Controller?)
    hDevice = CreateFileW(
        L"SDC1:",                    // Device name
        GENERIC_READ | GENERIC_WRITE, // Read/write access
        0,                           // No sharing
        NULL,                        // No security attributes
        OPEN_EXISTING,               // Open existing device
        0,                           // No special attributes
        NULL                         // No template file
    );

    if (hDevice == INVALID_HANDLE_VALUE) {
		LogError(L"CheckMountStatus invalid handle", command);
        return result; // Return 0xFFFFFFFF on failure
    }

    // Send IOCTL command
    success = DeviceIoControl(
        hDevice,                     // Device handle
        0x80032004,                  // Custom IOCTL code
        &command,                    // Input buffer (16-bit command)
        sizeof(command),             // Input buffer size
        &output,                     // Output buffer
        sizeof(output),              // Output buffer size
        &bytesReturned,              // Bytes returned
        NULL                         // No overlapped I/O
    );

	LogError(L"CheckMountStatus", output);

    if (success) {
        // Process output: return inverted LSB
        result = (~output & 1);
    }

	LogError(L"CheckMountStatus result", result);

    // Clean up
    CloseHandle(hDevice);
    return result;
}

/*
	This function signals the SD Card controller to initialise SD card slots.
	After inserting/removing a card, it is necessary to issue this command.
*/
void InitSDCards()
{
    HANDLE hDevice = CreateFileW(L"SDC1:",
                                 GENERIC_READ | GENERIC_WRITE,
                                 0,
                                 NULL,
                                 OPEN_EXISTING,
                                 0,
                                 NULL);

    if (hDevice != INVALID_HANDLE_VALUE) {
        short index = 0;
        for (int i = 0; i < 2; ++i)
        {
            BOOL result = DeviceIoControl(hDevice,
                                          0x80032004,
                                          &index,
                                          sizeof(index),
                                          NULL,
                                          0,
                                          NULL,
                                          NULL);
            if (!result)
                break;

            index++;
        }

        BYTE cmd = 0x11;
        DeviceIoControl(hDevice,
                        0x80032000,
                        &cmd,
                        sizeof(cmd),
                        NULL,
                        0,
                        NULL,
                        NULL);

        CloseHandle(hDevice);
    }
}

void SDController_CMD17() {
    HANDLE hDevice = CreateFileW(L"SDC1:",
                                 GENERIC_READ | GENERIC_WRITE,
                                 0,
                                 NULL,
                                 OPEN_EXISTING,
                                 0,
                                 NULL);

    if (hDevice != INVALID_HANDLE_VALUE) {

        BYTE cmd = 0x11;
        BOOL cmdResult = DeviceIoControl(hDevice,
                        0x80032000,
                        &cmd,
                        sizeof(cmd),
                        NULL,
                        0,
                        NULL,
                        NULL);

		LogError(L"SDController_CMD0x11 result", cmdResult);
        CloseHandle(hDevice);
	} else {
		LogError(L"SDController_CMD0x11, SDC1 handle is invalid", (long)hDevice);
	}
}



/*

	NAND handling functions

*/

// Helper function to log ioControlInput contents
void LogIoControlInput(LPCWSTR context, DWORD* ioControlInput) {
    WCHAR logBuffer[256];
    wsprintfW(logBuffer, L"%s: [0x%08X, 0x%08X, 0x%08X, 0x%08X]", 
              context, ioControlInput[0], ioControlInput[1], ioControlInput[2], ioControlInput[3]);
    LogError(logBuffer, 0); // Use 0 as the second parameter since LogError expects a DWORD
}

// Block sizes: 0-7: 8192 bytes, after 8: 65536 bytes
int WriteSingleFlashBlock(int block, DWORD blockSize, BYTE* buffer) {
	HANDLE flashDevice = CreateFileW(L"FMD1:",
                                 GENERIC_READ | GENERIC_WRITE,
                                 0,
                                 NULL,
                                 OPEN_EXISTING,
                                 (NEW_NAV ? 0x80 : 0),
                                 NULL);

	if ( flashDevice != INVALID_HANDLE_VALUE ) {
		DWORD ioControlInput[4] = {0};
		ZeroMemory(ioControlInput, 0x10);

		// Erase block
		ioControlInput[0] = block;
		ioControlInput[1] = 1;

		if (LOG_FLASH_WRITING)
			LogIoControlInput(L"ioControlInput for erase", ioControlInput);

		if (!DeviceIoControl(flashDevice, (NEW_NAV ? 0x111200c : 0x8011200C), ioControlInput, 8,
							 0, 0, NULL, NULL)) {
			CloseHandle(flashDevice);
			LogError(L"Cannot erase flash!", GetLastError());
			return 4;
		}

		// Write block
		ZeroMemory(ioControlInput, 0x10);

		DWORD resultDwords[2] = {0, 0};
		ioControlInput[0] = block;
		ioControlInput[1] = blockSize;
		ioControlInput[2] = (DWORD)buffer;
		ioControlInput[3] = (DWORD)resultDwords;

		if (LOG_FLASH_WRITING)
			LogIoControlInput(L"ioControlInput for write", ioControlInput);

		if (!DeviceIoControl(flashDevice, (NEW_NAV ? 0x1112004 : 0x80112004), ioControlInput, 0x10,
							 0, 0, NULL, NULL)) {
			CloseHandle(flashDevice);
			LogError(L"Cannot write flash!", GetLastError());
			return 3;
		}


		if (LOG_FLASH_WRITING) {
			LogError(L"FLASH WRITE RESULT1: ", resultDwords[0]);
			LogError(L"FLASH WRITE RESULT2: ", resultDwords[1]);
		}

		if (resultDwords[0] != blockSize) {
			CloseHandle(flashDevice);
			return 2;
		}
		CloseHandle(flashDevice);
		return 0;
	}
	return 1;
}

// Block sizes: 0-7: 8192 bytes, after 8: 65536 bytes
bool WriteSingleBlockFromFile(HANDLE flashDevice, FILE* file, BYTE* buffer, DWORD* ioControlInput, DWORD block, DWORD blockSize) {
	ZeroMemory(ioControlInput, 0x10);

	// Read block from file
	size_t readBytes = fread(buffer, 1, blockSize, file);
	if (readBytes == 0) {
		LogError(L"Read zero bytes!", readBytes);
		return false;
	}

	if (LOG_FLASH_WRITING)
		LogError(L"Read bytes from backup", readBytes);

	if (readBytes != blockSize) {
		LogError(L"WRITE BLOCK ERROR", block);
		LogError(L"Block size was not expected", readBytes);
		return false;
	}


	// Erase block
	ioControlInput[0] = block;
	ioControlInput[1] = 1;

	if (LOG_FLASH_WRITING)
		LogIoControlInput(L"ioControlInput for erase", ioControlInput);

	if (!DeviceIoControl(flashDevice, (NEW_NAV ? 0x111200c : 0x8011200C), ioControlInput, 8,
						 0, 0, NULL, NULL)) {
		LogError(L"Cannot erase flash!", GetLastError());
		return false;
	}

	// Write block
	ZeroMemory(ioControlInput, 0x10);

	DWORD resultDwords[2] = {0, 0};
	ioControlInput[0] = block;
	ioControlInput[1] = blockSize;
	ioControlInput[2] = (DWORD)buffer;
	ioControlInput[3] = (DWORD)resultDwords;

	if (LOG_FLASH_WRITING)
		LogIoControlInput(L"ioControlInput for write", ioControlInput);

	if (!DeviceIoControl(flashDevice, (NEW_NAV ? 0x1112004 : 0x80112004), ioControlInput, 0x10,
						 0, 0, NULL, NULL)) {
		LogError(L"Cannot write flash!", GetLastError());
		return false;
	}


	if (LOG_FLASH_WRITING) {
		LogError(L"FLASH WRITE RESULT1: ", resultDwords[0]);
		LogError(L"FLASH WRITE RESULT2: ", resultDwords[1]);
	}

	if (resultDwords[0] != blockSize) return false;

	return true;
}

int ReadSingleFlashBlock(int block, DWORD size, BYTE* output) {
	HANDLE hFMD1 = CreateFileW(L"FMD1:",0xc0000000,0,0,(NEW_NAV ? 3 : 0),(NEW_NAV ? 0x80 : 0),0);
	if ( hFMD1 != INVALID_HANDLE_VALUE ) {
		DWORD param[2] = { 0, 0 };
		param[0] = block;
		DWORD nRet = 0;
		if (DeviceIoControl(hFMD1,(NEW_NAV ? 0x1112000 : 0x80112000), param, 8, output, size, &nRet, 0)) {
			if ( nRet == size ) {
				CloseHandle(hFMD1);
				return 0;
			}
			CloseHandle(hFMD1);
			return 3;
		}
		CloseHandle(hFMD1);
		return 2;
	}
	return 1;
}

BOOL WriteProdDataToFile(int block, BYTE* prodData, DWORD dataSize) {
    WCHAR filePath[128];
    wsprintf(filePath, L"\\SystemSD\\%03dprod.bin", block);

    // Open or create the file
    HANDLE hFile = CreateFile(
        filePath,
        GENERIC_WRITE,
        0,
        NULL,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );

    if (hFile == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        LogError(L"Failed to open prod.bin, Error code:", error);
        return FALSE;
    }

    // Write prodData to the file
    DWORD bytesWritten = 0;
    BOOL success = WriteFile(
        hFile,
        prodData,
        dataSize,
        &bytesWritten,
        NULL
    );

    if (!success || bytesWritten != dataSize) {
        // Handle write error
        DWORD error = GetLastError();
        LogError(L"Failed to write prodbin. Error code: %d, Bytes written: %d\n",
                error);
		LogError(L"Bytes written:", bytesWritten);
        CloseHandle(hFile);
        return FALSE;
    }

    CloseHandle(hFile);

	LogError(L"Saved prodbin to \SystemSD\??prod.bin", 0);
    return TRUE;
}

int GetProdSection(CHAR* modelName, BYTE* productId, BYTE* productId2, BYTE* serial, BYTE* pin, BYTE* immoKey, BYTE* immoEnabled) {
	if (modelName == NULL && serial == NULL && productId == NULL && pin == NULL && productId2 == NULL && immoKey == NULL && immoEnabled == NULL) {
		LogError(L"GetProd: invalid args!", 3);
	    return 3;
	}

	BYTE prodData[0x2D1];
	ZeroMemory(&prodData, 0x2D1);
	int flashBlockReadResult = ReadSingleFlashBlock((NEW_NAV ? 2 : 5), 0x2D1, (BYTE*)prodData);
	if (flashBlockReadResult != 0) {
		LogError(L"GetProd: Reading PROG from flash failed", flashBlockReadResult);
		return 1;
	}

	if (productId != NULL)
		memcpy(productId, ((BYTE*)prodData) + 0x20, 4);

	if (productId2 != NULL)
		memcpy(productId2, ((BYTE*)prodData) + 0x30, 4);

	if (modelName != NULL)
		memcpy(modelName, ((BYTE*)prodData) + 0x40, 8);

	if (serial != NULL)
		memcpy(serial, ((BYTE*)prodData) + 0x50, 4);

	if (pin != NULL)
		memcpy(pin, ((BYTE*)prodData) + 0x60, 4);

	if (immoKey != NULL)
		memcpy(immoKey, ((BYTE*)prodData) + 0xA0, 4);

	if (immoEnabled != NULL)
		*immoEnabled = (NEW_NAV ? prodData[0x183] : prodData[0x193]);

	return 0;
}

int GetUnitIdPrefix(WORD* prefix) {
	BYTE prodData[0x2D1];
	ZeroMemory(&prodData, 0x2D1);
	if (ReadSingleFlashBlock((NEW_NAV ? 2 : 5), 0x2D1, (BYTE*)prodData) != 0) {
		LogError(L"GetUnitId: Reading PROD from flash failed", 1);
		return 1;
	}
	// BCD at +0x140; the first two bytes are the four digit prefix.
	BYTE a = prodData[0x140], b = prodData[0x141];
	if ((a & 0x0F) > 9 || (a >> 4) > 9 || (b & 0x0F) > 9 || (b >> 4) > 9)
		return 2;
	*prefix = (WORD)((a >> 4) * 1000 + (a & 0x0F) * 100 + (b >> 4) * 10 + (b & 0x0F));
	return 0;
}

int ReadFullSDPin(BYTE* pin) {
	if (pin == NULL) {
		LogError(L"ReadFullPin: invalid arg!", 3);
	    return 3;
	}
	BYTE prodData[0x2D1];
	ZeroMemory(&prodData, 0x2D1);
	int flashBlockReadResult = ReadSingleFlashBlock((NEW_NAV ? 2 : 5), 0x2D1, (BYTE*)prodData);
	if (flashBlockReadResult != 0) {
		LogError(L"GetProd: Reading PROG from flash failed", flashBlockReadResult);
		return 1;
	}

	memcpy(pin, ((BYTE*)prodData) + 0x100, 0x10);
	return 0;
}

typedef int (*SYS_CNF_READ_PTR)(uint code, byte *out, int len);
typedef int (*SYS_CNF_WRITE_PTR)(uint code, byte *data, int len);

int GetSysInfConfiguration(uint code, BYTE* dataOut, int len) {
	LogError(L"GetSysInfConfiguration", code);
	int result = 0;
	HMODULE hModule = LoadLibrary(L"SYS_INF.DLL");
    
    if (hModule != NULL)
    {
        SYS_CNF_READ_PTR pSysCnfRead = (SYS_CNF_READ_PTR)GetProcAddress(hModule, L"SYS_CNF_read");
        
        if (pSysCnfRead != NULL)
        {            
            result = pSysCnfRead(code, dataOut, len);
        }
        else
        {
			result = 2;
			LogError(L"GetSysInfConfiguration Error: Could not import function", GetLastError());
        }
    }
    else
    {
		result = 1;
		LogError(L"GetSysInfConfiguration Error: Could not import DLL", GetLastError());
    }
	return result;
}

int WriteSysInfConfiguration(uint code, BYTE *dataIn, int len)
{
	LogError(L"WriteSysInfConfiguration", code);
	int result = 0;
	HMODULE hModule = LoadLibrary(L"SYS_INF.DLL");
    
    if (hModule != NULL)
    {
        SYS_CNF_WRITE_PTR pSysCnfWrite = (SYS_CNF_WRITE_PTR)GetProcAddress(hModule, L"SYS_CNF_write");
        
        if (pSysCnfWrite != NULL)
        {            
            result = pSysCnfWrite(code, dataIn, len);
        }
        else
        {
			result = 2;
			LogError(L"GetSysInfConfiguration Error: Could not import function", GetLastError());
        }
    }
    else
    {
		result = 1;
		LogError(L"GetSysInfConfiguration Error: Could not import DLL", GetLastError());
    }
	return result;
}