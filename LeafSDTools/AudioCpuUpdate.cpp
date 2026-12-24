//  Link: COM port "SCI1:", 38400 baud, 8N1, no flow control.
//  TX: 10 02 LEN-DATA[LEN] 10 03 XOR
//                XOR = xor of LEN, DATA bytes, 0x10, 0x03.  (no DLE stuffing on TX)
//  RX: 10 02 LEN-DATA 10 03 CS   (0x10 inside data is sent as 10 10, CS is verified).  The device first answers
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

const int AUDUPD_OK_UNSURE  = 6; 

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

    // Short read steps, so that WaitFrame() can time every byte
    to.ReadIntervalTimeout        = 0;
    to.ReadTotalTimeoutMultiplier = 0;
    to.ReadTotalTimeoutConstant   = 10;
    SetCommTimeouts(h, &to);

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

// ---- Reliable link to the boot loader ---------------------------------------
// Behaviour of boot loader 0130 (from its disassembly):
//  * If it does not see our ACK (10 06), it repeats its PREVIOUS response after
//    75 ticks (~300 ms), a limited number of times.
//  * A frame which arrives while it still waits for that ACK is answered with
//    10 06 and then THROWN AWAY. Taking the repeated response for the answer to
//    the new frame leaves one 16-byte line unprogrammed (FF), without any error.
//  * A line which is already programmed must not be sent again: it returns
//    error 3 and then stays silent until power is removed.
// So on 0130 a line is sent again only when it was dropped.
//  * Boot loader 0131 drops frames in the same way, but accepts a repeated line.
//    There every line whose response is not certain is simply sent again.
// A response is certain if it comes sooner after the START of the previous line
// than the repeat period: a repeat cannot arrive that early.
const DWORD REPEAT_MS = 299;    // 75 ticks of 3.98 ms, if it cannot be measured
const DWORD QUIET_MS  = 700;    // > 2 repeat periods of the boot loader
const int   MAX_TRIES = 12;

static DWORD g_stale, g_resent, g_badCs;    // totals, logged at the end
static bool  g_ack;             // boot loader acknowledged our frame
static bool  g_stall;           // the head unit itself paused during this exchange
static bool  g_dirty;           // our ACK may be late: wait for silence before sending
static DWORD g_first, g_end;    // start and end time of the last response
static bool  g_holdAck;         // do not ACK the next response (to measure g_period)
static bool  g_canRepeat;       // boot loader accepts a line twice (0131 and later)
static bool  g_settled;         // line was silent before sending, nothing can be stale
static bool  g_unsure;          // last line was accepted, but may have been dropped
static DWORD g_period = REPEAT_MS;  // measured repeat period
static DWORD g_lineStart;       // start time of the previous line
static DWORD g_early;           // bytes received in the first 100 ms (a bare ACK is 2)

// Waits up to 'ms' for one valid response frame, which is acknowledged.
// t0 = time the request was sent. Returns the number of DATA bytes, 0 = silence.
int WaitFrame(HANDLE h, BYTE* out, int outMax, DWORD t0, DWORD ms)
{
    BYTE  buf[256];
    BYTE  c = 0, x = 0;
    int   n = 0, state = 0;
    DWORD start = GetTickCount();

    for (;;) {
        DWORD before = GetTickCount();
        if (before - start >= ms) return 0;
        bool got = ReadByte(h, &c);
        DWORD now = GetTickCount();
        if (now - before > 60) g_stall = true;      // a read step takes 10 ms
        if (!got) continue;
        if (now - t0 < 100) g_early++;

        switch (state) {
        case 0: // wait DLE
            if (c == DLE) state = 1;
            break;
        case 1: // DLE seen
            if (c == STX) { state = 2; n = 0; x = 0; g_first = now; }
            else if (c != DLE) {
                if (c == ACK) g_ack = true;         // device ACK of our frame
                state = 0;
            }
            break;
        case 2: // payload (first byte = LEN)
            x ^= c;
            if (c == DLE) state = 3;
            else if (n < (int)sizeof(buf)) buf[n++] = c;
            break;
        case 3: // DLE inside payload
            x ^= c;
            if (c == DLE) { if (n < (int)sizeof(buf)) buf[n++] = DLE; state = 2; }
            else if (c == ETX) state = 4;
            else if (c == STX) { state = 2; n = 0; x = 0; }
            else state = 0;
            break;
        case 4: // checksum byte
        {
            int cnt = n - 1; // strip LEN byte
            if (c != x || cnt <= 0 || buf[0] != cnt) {
                static const BYTE nak[2] = { DLE, NAK };
                g_badCs++;
                WriteAll(h, nak, 2);                // the response is repeated at once
                state = 0;
                break;
            }
            // Sent twice, so that losing one of them does no harm
            static const BYTE ack[4] = { DLE, ACK, DLE, ACK };
            if (!g_holdAck) WriteAll(h, ack, 4);
            g_holdAck = false;
            g_end = GetTickCount();
            if (g_end - before > 60) g_dirty = true;
            if (cnt > outMax) cnt = outMax;
            memcpy(out, buf + 1, cnt);
            return cnt;
        }
        }
    }
}

// Acknowledge everything that is still coming in, until the line is silent
void Quiet(HANDLE h)
{
    BYTE rx[64];
    for (int i = 0; i < 8; i++)
        if (WaitFrame(h, rx, sizeof(rx), GetTickCount(), QUIET_MS) <= 0) break;
}

// Sends DATA (already starting with 0x0D, cmd) and receives the answer.
// resp[0..4] = response with the leading 0x0D header stripped
// (ex. resp[0]=cmd+1, resp[1], resp[2] = status bytes).
// record = firmware line: a stale response has the same code as the right one
// there, so the two are told apart by timing.
bool Xfer(HANDLE h, const BYTE* data, int len, BYTE resp[5], DWORD ms, int tries, bool record)
{
    BYTE rx[64];
    const BYTE want = (BYTE)(data[1] + 1);
    int i;

    g_settled = false;
    for (int t = 0; t < tries; t++) {
        memset(resp, 0, 5);
        if (t) g_resent++;
        if (record && !g_settled && (g_dirty || GetTickCount() - g_lineStart > 100)) {
            Quiet(h);           // we were slow: start from a known state
            g_settled = true;
        }
        g_dirty = g_ack = g_stall = g_unsure = false;
        g_early = 0;

        DWORD prev = g_end, prevStart = g_lineStart, t0 = GetTickCount();
        if (record) g_lineStart = t0;
        if (!SendFrame(h, data, len)) return false;
        if (GetTickCount() - t0 > 100) g_stall = true;

        for (;;) {
            memset(rx, 0, sizeof(rx));
            int n = WaitFrame(h, rx, sizeof(rx), t0, ms);
            // Nothing at all: send again. This is right even if the frame was
            // ACKed: a dropped frame is ACKed too, while the response to a
            // written line would have been repeated within 'ms'.
            if (n <= 0) {
                if (record) { Quiet(h); g_settled = true; }
                break;
            }

            bool stale = rx[0] != HDR || rx[1] != want;
            if (record && !stale) {
                bool certain = g_settled || g_end - prevStart < g_period - 30;
                if (certain) {
                    if (g_stall || g_first - t0 > 100) g_dirty = true;
                } else if (g_canRepeat) {
                    stale = true;       // harmless if the line was written after all
                } else if (g_end - t0 < (DWORD)(len + 6) * 10 / 39) {
                    // Came before our line could even leave the wire (38400 baud):
                    // repeat of the previous response, the right one may still come
                    g_stale++;
                    g_ack = false;
                    g_early = 0;
                    continue;
                } else {
                    DWORD late = g_first - t0, since = g_first - prev;
                    if (!g_stall && g_early <= 3 && late > 100 &&
                        since + 19 >= g_period && since <= g_period + 16) {
                        stale = true;   // repeat period: our line was thrown away
                    } else {
                        g_dirty = true; // probably right, but after a pause
                        g_unsure = true;
                    }
                }
            }
            if (stale) {
                g_stale++;
                Quiet(h);
                g_settled = true;
                break;
            }

            for (i = 0; i < 5; i++)
                resp[i] = (i + 1 < n) ? rx[i + 1] : 0;
            return true;
        }
    }
    return false;
}

bool SimpleCmd(HANDLE h, BYTE cmd, BYTE resp[5], DWORD ms, int tries)
{
    BYTE d[3];
    int  n = 0;
    d[n++] = HDR;
    d[n++] = cmd;
    if (cmd == CMD_STARTUP_REQ) d[n++] = 0x01;    // 0D 04 01
    return Xfer(h, d, n, resp, ms, tries, false);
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
    return Xfer(h, d, 2 + recLen, resp, 1500, MAX_TRIES, true);
}

// The boot loader answers BOOT_REQ only once until it is reset. The version is
// remembered for an update that follows "READ BL VER.".
static bool g_verKnown = false;
static BYTE g_ver[2];

static void RememberVersion(const BYTE* v)
{
    g_ver[0] = v[0];
    g_ver[1] = v[1];
    g_verKnown = true;
}

int AudioCpuQueryBLVersion(BYTE* version) {
    BYTE  resp[5];

    ZeroMemory(resp, sizeof(resp));

    HANDLE h = OpenPort();
    if (h == INVALID_HANDLE_VALUE)
        return AUDUPD_BL_VER_ERR_SERIAL;

    if (!SimpleCmd(h, CMD_BOOT_REQ, resp, 6000, 1) || resp[0] != 1) {
        CloseHandle(h);
        return AUDUPD_BL_VER_ERR_QUERY;
    }
    CloseHandle(h);
    memcpy(version, resp + 1, 2);
    RememberVersion(version);
    return AUDUPD_BL_VER_OK;
}

static int DoAudioCpuUpdate(const BYTE* image, DWORD imageSize, const bool onlyBootloader)
{
    if (!image) return AUDUPD_FAILED;

    unsigned unsure = 0;
    BYTE  resp[5];
    BYTE* bootImg = NULL;

    HANDLE h = OpenPort();
    if (h == INVALID_HANDLE_VALUE)
        return AUDUPD_FAILED;

    g_stale = g_resent = g_badCs = 0;
    g_dirty = false;

    // Only the first BOOT_REQ is answered. After "READ BL VER." or an interrupted
    // update the boot loader already waits for STARTUP_REQ and there is no answer.
    if (SimpleCmd(h, CMD_BOOT_REQ, resp, 6000, 1) && resp[0] == 1) {
        RememberVersion(resp + 1);
        Log("BLDR %02X%02X\r\n", resp[1], resp[2]);
    } else {
        if (onlyBootloader && !g_verKnown) {
            CloseHandle(h);
            Log("CMD_BOOT_REQ error\r\n");
            return AUDUPD_FAILED;
        }
        Log("No answer to CMD_BOOT_REQ, trying CMD_STARTUP_REQ (up to 2 min)\r\n");
        PurgeComm(h, PURGE_RXCLEAR);
    }
    // Unknown version: treat it like 0130
    g_canRepeat = g_verKnown && (g_ver[0] > 0x01 || (g_ver[0] == 0x01 && g_ver[1] >= 0x31));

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

    // The ACK of this response is held back once, to measure after what time this
    // boot loader repeats a response.
    Quiet(h);
    g_period  = REPEAT_MS;
    g_holdAck = true;
    bool started = SimpleCmd(h, CMD_STARTUP_REQ, resp, 60000, 2);
    g_holdAck = false;
    if (!started || !RespOk(resp, 5)) {
        CloseHandle(h);
        Log("CMD_STARTUP_REQ error\r\n");
        free(bootImg);
        return AUDUPD_FAILED;
    }

    if (img.size > ADDR_START) {
        // Every line is sent once: boot loader 0130 programs it right away and
        // answers error 3 when the same line comes again.
        DWORD addr = ADDR_START;
        BYTE  rx[64];
        DWORD end = g_end;
        g_stall = false;
        if (WaitFrame(h, rx, sizeof(rx), end, QUIET_MS) > 0) {
            DWORD period = g_first - end;
            if (!g_stall && period >= 250 && period <= 400) g_period = period;
        }
        Log("Repeat period %u ms\r\n", static_cast<unsigned>(g_period));
        Quiet(h);
        g_dirty = true;

        for (;;) {
            if (addr == ADDR_SKIP_FROM) addr = ADDR_SKIP_TO;

            char rec[64];
            int  recLen = BuildRecord(img, addr, rec);

            if (!SendRecord(h, rec, recLen, resp) || !RespOk(resp, 7)) {
                CloseHandle(h);
                Log("CMD_TRANSFER_REQ error R(%02X %02X %02X) @%05X\r\n",
                    resp[0], resp[1], resp[2], static_cast<unsigned>(addr));
                free(bootImg);
                return AUDUPD_FAILED;
            }

            if (g_unsure) {
                unsure++;
                Log("\r\nLine %05X may be missing\r\n", static_cast<unsigned>(addr));
                // This part goes to a boot loader bank. Without COMPLETE_REQ it
                // is not marked valid, and the present boot loader stays in use.
                if (addr < ADDR_SKIP_FROM) {
                    CloseHandle(h);
                    Log("Boot loader copy is not certain, stopped.\r\n"
                        "Power cycle the HU and run the update again.\r\n");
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
    Quiet(h);
    if (!SimpleCmd(h, CMD_COMPLETE_REQ, resp, 30000, 3) || !RespOk(resp, 9)) {
        CloseHandle(h);
        Log("CMD_COMPLETE_REQ error\r\n");
        free(bootImg);
        return AUDUPD_FAILED;
    }

    CloseHandle(h);
    Log("Stale responses %u, lines resent %u, bad checksums %u\r\n",
        static_cast<unsigned>(g_stale), static_cast<unsigned>(g_resent), static_cast<unsigned>(g_badCs));

    free(bootImg);
    if (unsure) return AUDUPD_OK_UNSURE;
    return onlyBootloader ? AUDUPD_BOOTLOADER_UPDATED : AUDUPD_OK;
}

int AudioCpuUpdate(const BYTE* image, DWORD imageSize, const bool onlyBootloader)
{
    // Pauses of our own thread make stale responses harder to recognize
    int prio = GetThreadPriority(GetCurrentThread());
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    int rc = DoAudioCpuUpdate(image, imageSize, onlyBootloader);
    SetThreadPriority(GetCurrentThread(), prio);
    return rc;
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
        case AUDUPD_OK_UNSURE:
            Log("Audio CPU FW written, but the lines listed above may be missing.\r\n"
                "Run the update again, or read the chip back and compare.\r\n");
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
