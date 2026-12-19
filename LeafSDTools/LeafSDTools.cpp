#include "stdafx.h"
#include "FontText.h"
#include "LeafSDTools.h"
#include "Utils.h"
#include "Flash.h"
#include "Touch.h"
#include "ReadNAND.h"
#include "WriteNAND.h"
#include "UserSRAM.h"
#include "SDPinControl.h"
#include "ProdInf.h"
#include "ExitUpdateMode.h"
#include "AudioCpuUpdate.h"

#ifdef QY8XXX
const MenuButton* labels[] = {
	new MenuButton(1, "Read NAND"),
	new MenuButton(2, "Write NAND"),
	new MenuButton(3, "SRAM"),
	new MenuButton(5, "PRODUCT INF"),
	new MenuButton(6, "EXIT UPDATE")
};
#else
const MenuButton* labels[] = {
	new MenuButton(1, "Read NAND"),
	new MenuButton(2, "Write NAND"),
	new MenuButton(3, "SRAM"),
	new MenuButton(4, "SD PIN"),
	new MenuButton(5, "PRODUCT INF"),
	new MenuButton(7, "AUDIO CPU"),
	new MenuButton(6, "EXIT UPDATE")
};
#endif

const int NUM_BUTTONS = sizeof(labels) / sizeof(labels[0]);
const int BTN_ROWS = (SCREEN_HEIGHT - MENU_TOP + BTN_GAP) / (BTN_H + BTN_GAP);

void GetButtonPosition(int i, int* xRight, int* yTop) {
	int col = i / BTN_ROWS;
	int row = i % BTN_ROWS;
	*xRight = MENU_RIGHT - col * (BTN_W + BTN_GAP);
	*yTop = MENU_TOP + row * (BTN_H + BTN_GAP);
}

void RenderMenuOptions() {
	for (int i = 0; i < NUM_BUTTONS; i++) {
		int xRight, yTop;
		GetButtonPosition(i, &xRight, &yTop);
		if (RenderMenuButton(xRight, yTop, BTN_W, BTN_H, labels[i]) != 0) {
			break;
		}
	}
}

int GetPressedButton(int x, int y) {
	for (int i = 0; i < NUM_BUTTONS; i++) {
		int xRight, yTop;
		GetButtonPosition(i, &xRight, &yTop);
		if (x >= xRight - BTN_W && x < xRight &&
			y >= yTop && y < yTop + BTN_H) {
			return i;
		}
	}
	return -1;
}

int GetPressedButtonID(int x, int y) {
	int index = GetPressedButton(x, y);
	if (index < 0 || index >= NUM_BUTTONS) {
		return -1;
	}
	return labels[index]->id;
}


void ClearMenuOptionArea() {
	int cols = (NUM_BUTTONS + BTN_ROWS - 1) / BTN_ROWS;
	int width = cols * BTN_W + (cols - 1) * BTN_GAP;
	ClearArea(MENU_RIGHT - width, MENU_TOP, width, SCREEN_HEIGHT - MENU_TOP);
}

typedef int (WINAPI *LPCAPISetBootMode)(int param_1);

void SetBootMode() {
   HINSTANCE hDll = NULL;
   LPCAPISetBootMode pSetBootMode = NULL;
   SerialLog("Setting bootmode... \r\n");
   // Load the DLL
   hDll = LoadLibrary(TEXT("COMMONDLL.DLL"));
   if (hDll == NULL)
   {
		LogError(L"Failed to load COMMONDLL.DLL.", GetLastError());
		return;
   }

   // Get the function address
   pSetBootMode = (LPCAPISetBootMode)GetProcAddress(hDll, TEXT("CApi_SetBootMode"));
   if (pSetBootMode == NULL)
   {
		LogError(L"Failed to get address of CApi_SetBootMode.", GetLastError());
		FreeLibrary(hDll);
		return;
   }

   pSetBootMode(0);

   FreeLibrary(hDll);
   SerialLog("Bootmode set to 0!\r\n");
}




int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPTSTR lpCmdLine, int nCmdShow) {
	if (NEW_NAV) {
		//SetBootMode();
		// For QY8XXX turn on LCD
		//SerialLog("Turn on LCD..\r\n");
		HANDLE lcd = CreateFileW(L"LCD1:",0xc0000000,0,0x0,3,0,0x0);
		if (lcd == INVALID_HANDLE_VALUE) {
			SerialLog("Cannot open LCD!\r\n");
		}
		else {
		   BYTE lcdCtrl[1] = {0};
		   DeviceIoControl(lcd,0x800c20e0,lcdCtrl,1,0x0,0,0x0,0x0);
		   CloseHandle(lcd);
		}
	}
	//SerialLog("InitGraphic\r\n");
	if (InitGraphic() != 0) {
       SerialLog("Display init failed!\r\n");
	   // Avoid trapping in update mode, quit on failure
	   if (NEW_NAV) 
		  SetBootMode();
       return 1;
    }
	if (!NEW_NAV)
		InitSDCards();
    __try {

		while (TRUE) {
			Sleep(50);
			if (NEW_NAV) {
			   DrawBackground(0xA810);
			} else {
               DrawBackground(0x001F);
			}
			AdjustBoundaries(770);
			Sleep(50);
			// welcome banner
			PrintToScreen(2, "Leaf SD Tools");
			PrintToScreen(1, "\n\nVersion %s\n", TOOL_VERSION);

			CHAR model[9] = {0}; // 8 characters from PROD
			BYTE serial[4] = {0};
			BYTE productId[4] = {0};
			BYTE productId2[4] = {0};
			BYTE pin[4] = {0};
			BYTE immoKey[4] = {0};
			BYTE immoEnabled = 0;

			if (!IsLoggingEnabled()) {
				PrintToScreen(1, "Waiting for SD..");

				if (InitLogFile(L"\\SystemSD\\leafsdtools.log") != 0) {
					PrintToScreen(1, "FAIL\n");
				} else {
					PrintToScreen(1, "OK\n");
				}
				LogError(L"Start log", 0);
				if (DEBUG_FONT) {
					wchar_t* ftMsg = ascii_to_wchar(FT_Status());
					if (ftMsg) {
						LogError(ftMsg, 0);
						delete[] ftMsg;
					}
				}
			}

			int prodResult = GetProdSection((CHAR*)model, (BYTE*)productId,(BYTE*)productId2, (BYTE*)serial, (BYTE*)pin, (BYTE*) immoKey, &immoEnabled);
			if (prodResult == 0) {
				PrintToScreen(1, "MODEL: %s\n", model);
				PrintToScreen(1, "Product ID / ID Code: %02X %02X %02X %02X\n", ((BYTE*)productId)[0], ((BYTE*)productId)[1], ((BYTE*)productId)[2], ((BYTE*)productId)[3]);
				if (NEW_NAV)
					PrintToScreen(1, "Product ID / ID Code 2: %02X %02X %02X %02X\n", ((BYTE*)productId2)[0], ((BYTE*)productId2)[1], ((BYTE*)productId2)[2], ((BYTE*)productId2)[3]);
				PrintToScreen(1, "SERIAL: %02X %02X %02X %02X\n", ((BYTE*)serial)[0], ((BYTE*)serial)[1], ((BYTE*)serial)[2], ((BYTE*)serial)[3]);
				PrintToScreen(1, "SD Card PIN: %02X %02X %02X %02X\n", ((BYTE*)pin)[0], ((BYTE*)pin)[1], ((BYTE*)pin)[2], ((BYTE*)pin)[3]);
				PrintToScreen(1, "IMMO Code: %02X %02X %02X %02X\n", ((BYTE*)immoKey)[0], ((BYTE*)immoKey)[1], ((BYTE*)immoKey)[2], ((BYTE*)immoKey)[3]);
				if (NEW_NAV) {
					// QY8XXX IMMO check stored in CONF section
					int immoGetResult = GetSysInfConfiguration(0xF, &immoEnabled, 1);
					if (immoGetResult == 0) {
						PrintToScreen(1, "IMMO Check Enabled: %02X\n", (BYTE*)immoEnabled);
					} else {
						PrintToScreen(1, "Could not retrieve IMMO Status: %d\n", immoGetResult);
					}
				} else {
					PrintToScreen(1, "IMMO Check Enabled: %02X\n", (BYTE*)immoEnabled);
				}
			} else {
				PrintToScreen(1, "Could not read device section: 0x%04X \n", prodResult);
			}

			Sleep(400);

			// check for file flag commands
			DWORD dmpAttrib = GetFileAttributes(L"\\SystemSD\\dumpnand.txt");
            BOOL dumpNandExists = (dmpAttrib != INVALID_FILE_ATTRIBUTES && !(dmpAttrib & FILE_ATTRIBUTE_DIRECTORY));

			if (dumpNandExists) {
				RunReadNAND(true);
			}

			dmpAttrib = GetFileAttributes(L"\\SystemSD\\writenand.txt");
            dumpNandExists = (dmpAttrib != INVALID_FILE_ATTRIBUTES && !(dmpAttrib & FILE_ATTRIBUTE_DIRECTORY));

			if (dumpNandExists) {
				RunWriteNAND(true);
			}

			dmpAttrib = GetFileAttributes(L"\\SystemSD\\writeprod.txt");
			dumpNandExists = (dmpAttrib != INVALID_FILE_ATTRIBUTES && !(dmpAttrib & FILE_ATTRIBUTE_DIRECTORY));

			if (dumpNandExists) {
				RunProdInfMenu(true);
			}

			RenderMenuOptions();
			int btn = -1;
			while (TRUE) {
				LCDTouchEvent* touchEvt = WaitForTouch(INFINITE);
				if (touchEvt != NULL) {
					if (btn == -1) {
						btn = GetPressedButtonID(touchEvt->xCoord, touchEvt->yCoord);
						if (btn != -1 && NEW_NAV)
							break;
					}
				} else if (btn != -1 && !NEW_NAV) {
					LogError(L"Valid btn", btn);
					// Once user has lifted their finger off / touch events have stopped, continue.
					break;
				}
			}

			switch (btn) {
			case 1:
				RunReadNAND(false);
				break;
			case 2:
				RunWriteNAND(false);
				break;
			case 3:
				RunUserSRAM();
				break;
			case 4:
				RunSDPinControlMenu();
				break;
			case 5:
				RunProdInfMenu(false);
				break;
			case 6:
				RunExitUpdate();
				break;
			case 7:
				RunAudioCpuMenu();
				break;
			default:
				continue;
			}

			ResetTextRenderer();
		}

    } __except (EXCEPTION_EXECUTE_HANDLER) {
		// Avoid trapping in update mode, quit on failure
	    if (NEW_NAV) 
		  SetBootMode();
        WCHAR errorMsg[256];
	    DrawBackground(0xF000);
		AdjustTextPosition(0, 0);
		Sleep(100);
	    wsprintf(errorMsg, L"Exception occurred: 0x%08X", GetExceptionCode());
		PrintToScreen(4, "FATAL ERROR\n\n");
    	char* msg = wchar_to_ascii(errorMsg);
    	PrintToScreen(1, "%s", msg ? msg : "");
    	delete[] msg;
		Sleep(100);
        LogError(errorMsg, GetExceptionCode());
    }
	DestroySurfaces();
    CleanupLog();
	while (TRUE) {
		Sleep(500);
	}
    return 0;
}