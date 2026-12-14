//  Link: COM port "SCI1:", 38400 baud, 8N1, no flow control.
//  TX: 10 02 LEN-DATA[LEN] 10 03 XOR
//                XOR = xor of LEN, DATA bytes, 0x10, 0x03.  (no DLE stuffing on TX)
//  RX: 10 02 LEN-DATA 10 03 CS   (0x10 inside data is sent as 10 10, CS is read but not verified).  The device first answers
//                frame with "10 06" (ACK) which is skipped; after a complete
//                response frame, send "10 06" back.
//  DATA: 0D <cmd> [args]      (response: 0D <cmd+1> b1 b2)
//
//  cmd 0  BOOT_REQ     DATA = 0D 00          -> resp 01 vH vL  (vL=='1' = current boot loader)
//  cmd 4  STARTUP_REQ  DATA = 0D 04 01       -> resp 05 00 00
//  cmd 6  TRANSFER_REQ DATA = 0D 06 "S2.....\r\n"  (one ASCII S-record,
//                                              16 data bytes) -> resp 07 00 00
//  cmd 8  COMPLETE_REQ DATA = 0D 08          -> resp 09 00 00
//
#include "stdafx.h"
#include "AudioCpuUpdate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "Utils.h"
#include "Display.h"
#include "Logger.h"
#include "Flash.h"
#include "Touch.h"

const int LABELS_COUNT = 4;

const char* acuLabels[] = {"READ BL VER.", "UPDATE ONLY BL", "UPDATE FW", "EXIT"};

void RenderACUMenuOptions() {
    int y = 20;
    for (int i = 0; i < LABELS_COUNT; i++) {
        if (RenderButtonWithState(780, y, 180, 45, acuLabels[i], true) != 0) {
            break;
        }
        y += 40 + 20; // Move down for next button
    }
}

int GetPressedACUButton(int x, int y, int x_right, int y_top, int w, int h, int gap, int num_buttons) {
    int button_x = x_right - w; // Top-left x (e.g., 800 - 150 = 650)
    int button_y = y_top;

    for (int i = 0; i < num_buttons; i++) {
        // Check if (x, y) is within button bounds
        if (x >= button_x && x < button_x + w &&
            y >= button_y && y < button_y + h) {
            return i; // Return button index (0 to 4)
            }
        button_y += h + gap; // Move to next button
    }
    return -1; // No button pressed
}

void InitACUMainMenu(bool renderMenuOpts) {
    ResetTextRenderer();
    DrawBackground(0x0010);
    AdjustBoundaries(600);
    WaitForScreenUntouch();
    Sleep(50);
    WaitForScreenUntouch();
    Sleep(50);
    PrintToScreen(2, "AUDIO CPU");
    PrintToScreen(1, "\n\nUpdate Audio Micon Firmware.\nWARN! Don't fuck around, you can hard-brick your unit!\nBL = Bootloader, FW = Firmware\n\n");
    if (renderMenuOpts)
        RenderACUMenuOptions();
    Sleep(50);
}

const LPCWSTR DEFAULT_MICON_PATH = L"\\SystemSD\\audiomicon.bin";


const BYTE DLE = 0x10;
const BYTE STX = 0x02;
const BYTE ETX = 0x03;
const BYTE ACK = 0x06;
const BYTE NAK = 0x15;
const BYTE HDR = 0x0D;

const BYTE CMD_BOOT_REQ     = 0;
const BYTE CMD_STARTUP_REQ  = 4;
const BYTE CMD_TRANSFER_REQ = 6;
const BYTE CMD_COMPLETE_REQ = 8;

const DWORD ADDR_START      = 0x1000;
const DWORD ADDR_SKIP_FROM  = 0x5000;
const DWORD ADDR_SKIP_TO    = 0x9000;
const DWORD BOOT_CODE_SIZE  = 0x9000;   // bytes copied from firmware
const DWORD BOOT_IMAGE_SIZE = 0x9040;   // + 64 byte trailer
const DWORD BOOT_SUM_FROM   = 0x1000;
const DWORD BOOT_SUM_LEN    = 0x4000;
const DWORD BOOT_SUM_POS    = 0x9022;


// 64 bytes of machine code appended to the boot loader image.
// This blob verifies new bootloader arrived intact and is safe to run.
const BYTE kBLVerifier[64] = {
    0x20,0x76,0x00,0x10,0x00,0x68,0x00,0x60,0x00,0x58,0x20,0x56,0x00,0x40,0x0E,0x78,
    0xCC,0x79,0x0F,0x87,0x00,0x00,0xD0,0x59,0x8B,0x00,0x41,0x62,0xEA,0x61,0x86,0xFD,
    0x20,0x0E,0x55,0x00,0xE1,0x59,0xAA,0x05,0xE5,0x05,0x20,0x76,0x00,0x50,0x41,0x6A,
    0x62,0x6A,0xA6,0xED,0x62,0x6A,0xB6,0x05,0x20,0x76,0x08,0x06,0x6E,0x00,0xFF,0xFF
};


void Log(const char* fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
    va_end(ap);
    buf[sizeof(buf) - 1] = 0;
    // Log to serial+display
    SerialLog(buf);
    PrintToScreen(1, buf);
}


HANDLE OpenPort()
{
    HANDLE h = CreateFileW(L"SCI1:", GENERIC_READ | GENERIC_WRITE, 0, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return INVALID_HANDLE_VALUE;

    if (!SetupComm(h, 0x400, 0x400)) {
        CloseHandle(h);
        return INVALID_HANDLE_VALUE;
    }

    COMMTIMEOUTS to;
    memset(&to, 0, sizeof(to));
    to.ReadIntervalTimeout         = MAXDWORD;
    to.ReadTotalTimeoutMultiplier  = 0;
    to.ReadTotalTimeoutConstant    = 0;
    to.WriteTotalTimeoutMultiplier = 1;
    to.WriteTotalTimeoutConstant   = 500;
    SetCommTimeouts(h, &to);

    DCB dcb;
    memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(DCB);
    dcb.BaudRate  = 38400;
    dcb.fBinary   = 1;               // everything else (flow control etc.) = 0
    dcb.ByteSize  = 8;
    dcb.Parity    = NOPARITY;
    dcb.StopBits  = ONESTOPBIT;
    if (!SetCommState(h, &dcb)) {
        CloseHandle(h);
        return INVALID_HANDLE_VALUE;
    }

    PurgeComm(h, PURGE_RXCLEAR);
    return h;
}

bool WriteAll(HANDLE h, const BYTE* p, DWORD n)
{
    DWORD w = 0;
    return WriteFile(h, p, n, &w, NULL) && w == n;
}

bool ReadByte(HANDLE h, BYTE* b)
{
    DWORD r = 0;
    if (!ReadFile(h, b, 1, &r, NULL)) return false;
    return r == 1;
}

// DLE/STX framed transmit
bool SendFrame(HANDLE h, const BYTE* data, int len)
{
    BYTE f[3 + 255 + 3];
    int n = 0;
    f[n++] = DLE;
    f[n++] = STX;
    f[n++] = (BYTE)len;
    memcpy(f + n, data, len);
    n += len;
    f[n++] = DLE;
    f[n++] = ETX;
    BYTE x = 0;
    for (int i = 2; i < n; i++) x ^= f[i];
    f[n++] = x;
    return WriteAll(h, f, n);
}

// Receive one response frame.  Returns number of DATA bytes copied to out
int ReceiveFrame(HANDLE h, BYTE* out, int outMax)
{
    COMMTIMEOUTS to;
    memset(&to, 0, sizeof(to));
    to.ReadIntervalTimeout        = 5000;
    to.ReadTotalTimeoutMultiplier = 5000;
    to.ReadTotalTimeoutConstant   = 5000;
    SetCommTimeouts(h, &to);

    BYTE buf[256];
    int  n = 0, state = 0;
    BYTE c;

    for (;;) {
        if (!ReadByte(h, &c)) return 0;

        switch (state) {
        case 0: // wait DLE
            if (c == DLE) state = 1;
            break;
        case 1:  // DLE seen
            if (c == STX)                 { state = 2; n = 0; }
            else if (c == ACK || c == NAK) state = 0;   // device ACK of our frame
            break;
        case 2: // payload (first byte = LEN)
            if (c == DLE) state = 3;
            else if (n < (int)sizeof(buf)) buf[n++] = c;
            break;
        case 3: // DLE inside payload
            if (c == DLE) { if (n < (int)sizeof(buf)) buf[n++] = DLE; state = 2; }
            else if (c == ETX) state = 4;
            break;
        case 4: // checksum byte?
        {
            static const BYTE ack[2] = { DLE, ACK };
            WriteAll(h, ack, 2);
            int cnt = n - 1; // strip LEN byte
            if (cnt <= 0) return 0;
            if (cnt > outMax) cnt = outMax;
            memcpy(out, buf + 1, cnt);
            return cnt;
        }
        }
    }
}

// Sends DATA (already starting with 0x0D, cmd) and receives the answer.
// resp[0..4] = response with the leading 0x0D header stripped
// (ex. resp[0]=cmd+1, resp[1], resp[2] = status bytes).
bool Xfer(HANDLE h, const BYTE* data, int len, BYTE resp[5])
{
    BYTE rx[64];
    memset(resp, 0, 5);
    memset(rx, 0, sizeof(rx));

    SendFrame(h, data, len);
    int n = ReceiveFrame(h, rx, sizeof(rx));
    if (n <= 0) return false;

    for (int i = 0; i < 5; i++)
        resp[i] = (i + 1 < n) ? rx[i + 1] : 0;
    return true;
}

bool SimpleCmd(HANDLE h, BYTE cmd, BYTE resp[5])
{
    BYTE d[3];
    int  n = 0;
    d[n++] = HDR;
    d[n++] = cmd;
    if (cmd == CMD_STARTUP_REQ) d[n++] = 0x01;    // 0D 04 01
    return Xfer(h, d, n, resp);
}

inline bool RespOk(const BYTE r[5], BYTE code)
{
    return r[0] == code && r[1] == 0 && r[2] == 0;
}

struct Image {
    const BYTE* p;
    DWORD size;
    // Bytes past the end read as 0xFF
    BYTE at(DWORD a) const { return a < size ? p[a] : 0xFF; }
};

// Builds one S2 record text for 'addr'. Returns length (without NUL).
int BuildRecord(const Image& img, DWORD addr, char* out /* >= 64 */)
{
    int  n   = sprintf(out, "S2%02X%06X", 0x14, (unsigned)(addr & 0xFFFFFF));
    BYTE sum = (BYTE)(0x14 + (addr >> 16) + (addr >> 8) + addr);
    for (int i = 0; i < 16; i++) {
        BYTE b = img.at(addr + i);
        n  += sprintf(out + n, "%02X", b);
        sum = (BYTE)(sum + b);
    }
    n += sprintf(out + n, "%02X\r\n", (BYTE)(0xFF - sum));
    return n;
}

bool SendRecord(HANDLE h, const char* rec, int recLen, BYTE resp[5])
{
    BYTE d[2 + 64];
    d[0] = HDR;
    d[1] = CMD_TRANSFER_REQ;
    memcpy(d + 2, rec, recLen);
    return Xfer(h, d, 2 + recLen, resp);
}

int AudioCpuQueryBLVersion(BYTE* version) {
    BYTE  resp[5];

    ZeroMemory(resp, sizeof(resp));

    HANDLE h = OpenPort();
    if (h == INVALID_HANDLE_VALUE)
        return AUDUPD_BL_VER_ERR_SERIAL;

    if (!SimpleCmd(h, CMD_BOOT_REQ, resp) || resp[0] != 1) {
        CloseHandle(h);
        return AUDUPD_BL_VER_ERR_QUERY;
    }
    CloseHandle(h);
    memcpy(version, resp + 1, 2);
    return AUDUPD_BL_VER_OK;
}

int AudioCpuUpdate(const BYTE* image, DWORD imageSize, const bool onlyBootloader)
{
    if (!image) return AUDUPD_FAILED;

    BYTE  resp[5];
    BYTE* bootImg = NULL;

    HANDLE h = OpenPort();
    if (h == INVALID_HANDLE_VALUE)
        return AUDUPD_FAILED;

    if (!SimpleCmd(h, CMD_BOOT_REQ, resp) || resp[0] != 1) {
        CloseHandle(h);
        Log("CMD_BOOT_REQ error\r\n");
        return AUDUPD_FAILED;
    }
    Log("BLDR %02X%02X\r\n", resp[1], resp[2]);

    Image img = { image, imageSize };

    if (onlyBootloader) {
        if (imageSize < BOOT_CODE_SIZE) {
            CloseHandle(h);
            return AUDUPD_FAILED;
        }
        bootImg = (BYTE*)malloc(BOOT_IMAGE_SIZE);
        if (!bootImg) {
            CloseHandle(h);
            return AUDUPD_FAILED;
        }

        memcpy(bootImg, image, BOOT_CODE_SIZE);
        // Insert BL verifier
        memcpy(bootImg + BOOT_CODE_SIZE, kBLVerifier, sizeof(kBLVerifier));

        BYTE sum = 0;
        for (DWORD i = 0; i < BOOT_SUM_LEN; i++)
            sum = (BYTE)(sum + bootImg[BOOT_SUM_FROM + i]);
        bootImg[BOOT_SUM_POS] = sum;

        img.p    = bootImg;
        img.size = BOOT_IMAGE_SIZE;
        Log("Updating boot loader first...\r\n");
    }

    if (!SimpleCmd(h, CMD_STARTUP_REQ, resp) || !RespOk(resp, 5)) {
        CloseHandle(h);
        Log("CMD_STARTUP_REQ error\r\n");
        free(bootImg);
        return AUDUPD_FAILED;
    }

    if (img.size > ADDR_START) {
        const int repeats = onlyBootloader ? 1 : 2; // normal mode is sent twice
        DWORD addr = ADDR_START;

        for (;;) {
            if (addr == ADDR_SKIP_FROM) addr = ADDR_SKIP_TO;

            char rec[64];
            int  recLen = BuildRecord(img, addr, rec);

            for (int r = 0; r < repeats; r++) {
                if (!SendRecord(h, rec, recLen, resp) || !RespOk(resp, 7)) {
                    CloseHandle(h);
                    Log("CMD_TRANSFER_REQ error R(%02X %02X %02X)\r\n",
                        resp[0], resp[1], resp[2]);
                    free(bootImg);
                    return AUDUPD_FAILED;
                }
            }

            if ((addr & 0xFF) == 0)
                Log("\r%05X/%05X", static_cast<unsigned>(addr), static_cast<unsigned>(img.size));

            addr += 16;
            if (addr >= img.size) break;
        }
    }

    Log("\r\nFW transfer complete.\r\nFinalizing...\r\n");
    if (!SimpleCmd(h, CMD_COMPLETE_REQ, resp) || !RespOk(resp, 9)) {
        CloseHandle(h);
        Log("CMD_COMPLETE_REQ error\r\n");
        free(bootImg);
        return AUDUPD_FAILED;
    }

    CloseHandle(h);

    Log("Audio CPU Update done!\r\n");

    free(bootImg);
    return onlyBootloader ? AUDUPD_BOOTLOADER_UPDATED : AUDUPD_OK;
}


int AudioCpuUpdateFromFile(LPCWSTR path, bool onlyBootloader)
{
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        Log("Cannot open firmware file\r\n");
        return AUDUPD_FAILED;
    }

    DWORD size = GetFileSize(f, NULL);
    if (size == 0 || size == 0xFFFFFFFF || size > 0x100000) {
        CloseHandle(f);
        Log("Bad firmware file size\r\n");
        return AUDUPD_FAILED;
    }

    BYTE* buf = (BYTE*)malloc(size);
    if (!buf) {
        CloseHandle(f);
        Log("Cannot allocate memory for audio FW\r\n");
        return AUDUPD_FAILED;
    }

    DWORD got = 0;
    DWORD total = 0;

    while (total < size && ReadFile(f, buf + total, size - total, &got, NULL) && got)
        total += got;

    CloseHandle(f);

    int rc = AUDUPD_FAILED;
    if (total == size) {
        Log("Starting Audio CPU update.\r\n");
        rc = AudioCpuUpdate(buf, size, onlyBootloader);
    } else {
        Log("Firmware file read error\r\n");
    }
    free(buf);
    return rc;
}

static void StartAudioMiconUpdate(const bool onlyBootloader) {
    PrintToScreen(1, onlyBootloader ? "Only bootloader" : "Only firmware");
    PrintToScreen(1, ", using path: %s\r\n", wchar_to_ascii(DEFAULT_MICON_PATH));
    int updateResult = AudioCpuUpdateFromFile(DEFAULT_MICON_PATH, onlyBootloader);
    switch (updateResult) {
        case AUDUPD_BOOTLOADER_UPDATED:
            Log("Audio CPU Bootloader updated!\r\nWARNING!! PLEASE POWER CYCLE HU BEFORE DOING ANYTHING ELSE!");
            break;
        case AUDUPD_FAILED:
            Log("Audio CPU update failed!!!\r\n");
            break;
        case AUDUPD_OK:
            Log("Audio CPU FW Update success!\r\n");
            break;
        default:
            Log("Update result unknown: %d\r\n", updateResult);
    }
}

void GetBLVersionToConsole() {
    PrintToScreen(1, "Requesting Bootloader version from Audio Micon..\n\n");
    BYTE version[2] = {0};
    int blQueryResult = AudioCpuQueryBLVersion(version);
    if (blQueryResult == AUDUPD_BL_VER_OK) {
        Log("Bootloader version: %02X%02X\r\n", version[0], version[1]);
    } else if (blQueryResult == AUDUPD_BL_VER_ERR_QUERY) {
        PrintToScreen(1, "Micon response error!\n\n");
    } else if (blQueryResult == AUDUPD_BL_VER_ERR_SERIAL) {
        PrintToScreen(1, "Could not open Micon UART connection!\n\n");
    } else {
        PrintToScreen(1, "Micon unknown error! %d\n\n", blQueryResult);
    }
}

void RunAudioCpuMenu() {
    InitACUMainMenu(true);
    if (NEW_NAV) {
        PrintToScreen(1, "Sorry, this functionality is available for your model!\n");
        Sleep(5000);
        WaitForScreenUntouch();
        return;
    }
    BYTE serial[4] = {0};
    BYTE productId[4] = {0};
    LogError(L"GetProdSection!", 0);
    int prodResult = GetProdSection(NULL, (BYTE*)productId, NULL, (BYTE*)serial, NULL, NULL, NULL);
    if (prodResult != 0) {
        LogError(L"GetProdSection fail!", prodResult);
        PrintToScreen(1, "Could not read device section: %u\n", prodResult);
    } else {
        while (TRUE) {
            RenderACUMenuOptions();

            int btn = -1;
            while (TRUE) {
                LCDTouchEvent* touchEvt = WaitForTouch(INFINITE);
                if (touchEvt != NULL) {
                    if (btn == -1) {
                        btn = GetPressedACUButton(touchEvt->xCoord, touchEvt->yCoord, 780, 20, 180, 45, 20, LABELS_COUNT);
                        if (btn != -1 && NEW_NAV)
                            break;
                    }
                } else if (btn != -1 && !NEW_NAV) {
                    // Once user has lifted their finger off / touch events have stopped, continue.
                    break;
                }
            }
            if (btn != 3) {
                InitACUMainMenu(false);
                WaitForScreenUntouch();
            }
            switch (btn) {
                case 0:
                    GetBLVersionToConsole();
                    break;
                case 1:
                    StartAudioMiconUpdate(true);
                    break;
                case 2:
                    StartAudioMiconUpdate(false);
                    break;
                case 3:
                    WaitForScreenUntouch();
                    return;
            }
        }

        WaitForScreenUntouch();
        return;
    }
    Sleep(500);
    WaitForScreenUntouch();
}