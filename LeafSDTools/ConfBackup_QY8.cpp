#include "stdafx.h"
#include "ConfBackup.h"
#include "Flash.h"
#include "Logger.h"
#include "Display.h"
#include "Touch.h"

// The vehicle configuration (CONF block) as the firmware exposes it:
// 0x88 items behind SYS_CNF_read / SYS_CNF_write in SYS_INF.DLL.
const int CONF_ITEMS = 0x88;
const int CONF_MAX_LEN = 1497;
const int CONF_DATA_SIZE = 2911;
const DWORD CONF_MAX_FILE = 0x4000;

// The firmware rejects any other length. {first item, count, bytes each}
const WORD confLengths[][3] = {
    {0x00, 1, 1}, {0x01, 1, 2}, {0x02, 33, 1}, {0x23, 1, 2}, {0x24, 1, 1},
    {0x25, 4, 2}, {0x29, 1, 3}, {0x2A, 7, 1}, {0x31, 1, 15}, {0x32, 7, 1},
    {0x39, 1, 84}, {0x3A, 1, 400}, {0x3B, 12, 1}, {0x47, 1, 1497},
    {0x48, 1, 550}, {0x49, 2, 22}, {0x4B, 60, 4}, {0x87, 1, 5}
};
const int CONF_RUNS = sizeof(confLengths) / sizeof(confLengths[0]);

// The IMMO check has its own button. A backup from another car would turn it back on.
const int CONF_ITEM_IMMO = 0xF;

// Screen lines available for the list of changes.
const int CONF_LIST_LINES = 6;
const int CONF_LINE_COLS = 48;

// Defined in ProdInf_QY8.cpp
void InitProdInfMainMenu(bool renderMenuOpts);
BOOL WriteBufferToFile(const WCHAR* filePath, const BYTE* buffer, DWORD size);

typedef int (*CONF_IO_PTR)(uint code, byte* data, int len);
CONF_IO_PTR pConfRead = NULL;
CONF_IO_PTR pConfWrite = NULL;

// Resolved once, and without the log line per call that Flash.cpp writes.
BOOL LoadConfApi() {
    if (pConfRead != NULL && pConfWrite != NULL)
        return TRUE;
    HMODULE hModule = LoadLibrary(L"SYS_INF.DLL");
    if (hModule == NULL)
        return FALSE;
    pConfRead = (CONF_IO_PTR)GetProcAddress(hModule, L"SYS_CNF_read");
    pConfWrite = (CONF_IO_PTR)GetProcAddress(hModule, L"SYS_CNF_write");
    return pConfRead != NULL && pConfWrite != NULL;
}

struct ConfSet {
    BYTE data[CONF_DATA_SIZE];
    int offset[CONF_ITEMS];
    int length[CONF_ITEMS];
};

void InitConfSet(ConfSet* set) {
    int pos = 0;
    memset(set->data, 0, CONF_DATA_SIZE);
    for (int r = 0; r < CONF_RUNS; r++) {
        for (int n = 0; n < confLengths[r][1]; n++) {
            int id = confLengths[r][0] + n;
            set->offset[id] = pos;
            set->length[id] = confLengths[r][2];
            pos += confLengths[r][2];
        }
    }
}

void ConfPause() {
    Sleep(500);
    WaitForScreenUntouch();
}

// Returns the first item that could not be read, or -1 when all were.
int ReadConfSet(ConfSet* set, int* error) {
    InitConfSet(set);
    for (int id = 0; id < CONF_ITEMS; id++) {
        int result = pConfRead(id, set->data + set->offset[id], set->length[id]);
        if (result != 0) {
            *error = result;
            return id;
        }
    }
    return -1;
}

// name is what the user sees, path is the same file on the card.
void ConfFilePath(WCHAR* path, char* name, const char* suffix, BYTE* serial, BYTE* productId) {
    sprintf(name, "conf_%02X%02X%02X%02X_%02X%02X%02X%02X%s.txt",
        productId[0], productId[1], productId[2], productId[3],
        serial[0], serial[1], serial[2], serial[3], suffix);
    wcscpy(path, L"\\SystemSD\\");
    WCHAR* end = path + wcslen(path);
    while ((*end++ = (WCHAR)*name++) != 0)
        ;
}

int PutHex(char* out, const BYTE* data, int len) {
    const char* digits = "0123456789ABCDEF";
    for (int i = 0; i < len; i++) {
        out[i * 2] = digits[data[i] >> 4];
        out[i * 2 + 1] = digits[data[i] & 0xF];
    }
    return len * 2;
}

BOOL SaveConfSet(const WCHAR* path, ConfSet* set, const CHAR* model, BYTE* serial, BYTE* productId) {
    char* text = (char*)malloc(CONF_MAX_FILE);
    if (text == NULL)
        return FALSE;

    int pos = sprintf(text, "LEAFSDTOOLS CONF 1\r\nMODEL %s\r\nPRODUCT %02X%02X%02X%02X\r\nSERIAL %02X%02X%02X%02X\r\nITEMS %02X\r\n",
        model, productId[0], productId[1], productId[2], productId[3],
        serial[0], serial[1], serial[2], serial[3], CONF_ITEMS);
    for (int id = 0; id < CONF_ITEMS; id++) {
        pos += sprintf(text + pos, "%02X %04X ", id, set->length[id]);
        pos += PutHex(text + pos, set->data + set->offset[id], set->length[id]);
        text[pos++] = '\r';
        text[pos++] = '\n';
    }
    pos += sprintf(text + pos, "END\r\n");

    BOOL saved = WriteBufferToFile(path, (BYTE*)text, pos);
    free(text);
    return saved;
}

int HexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

// Reads digits hex characters at *p and moves past them. -1 on anything else.
int TakeHex(const char** p, int digits) {
    int value = 0;
    for (int i = 0; i < digits; i++) {
        int v = HexValue((*p)[i]);
        if (v < 0)
            return -1;
        value = value * 16 + v;
    }
    *p += digits;
    return value;
}

BOOL TakeWord(const char** p, const char* word) {
    size_t len = strlen(word);
    if (strncmp(*p, word, len) != 0)
        return FALSE;
    *p += len;
    return TRUE;
}

BOOL TakeLineEnd(const char** p) {
    if (**p == '\r')
        (*p)++;
    if (**p != '\n')
        return FALSE;
    (*p)++;
    return TRUE;
}

// 0 = loaded, 1 = no file, 2 = not a backup this version understands,
// 3 = another item layout, 4 = damaged item line (item in *badItem).
int LoadConfSet(const WCHAR* path, ConfSet* set, CHAR* model, BYTE* serial, int* badItem) {
    HANDLE file = CreateFile(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return 1;

    DWORD size = GetFileSize(file, NULL);
    char* text = NULL;
    DWORD bytesRead = 0;
    if (size > 0 && size < CONF_MAX_FILE)
        text = (char*)malloc(size + 1);
    if (text == NULL || !ReadFile(file, text, size, &bytesRead, NULL) || bytesRead != size) {
        CloseHandle(file);
        free(text);
        return 2;
    }
    CloseHandle(file);
    text[size] = 0;

    int result = 2;
    const char* p = text;
    InitConfSet(set);
    *badItem = -1;

    do {
        if (!TakeWord(&p, "LEAFSDTOOLS CONF 1") || !TakeLineEnd(&p) || !TakeWord(&p, "MODEL "))
            break;
        int n = 0;
        while (n < 8 && *p >= ' ')
            model[n++] = *p++;
        model[n] = 0;
        if (!TakeLineEnd(&p) || !TakeWord(&p, "PRODUCT ") || TakeHex(&p, 4) < 0 || TakeHex(&p, 4) < 0 || !TakeLineEnd(&p) || !TakeWord(&p, "SERIAL "))
            break;
        for (n = 0; n < 4; n++) {
            int b = TakeHex(&p, 2);
            if (b < 0)
                break;
            serial[n] = (BYTE)b;
        }
        if (n < 4 || !TakeLineEnd(&p) || !TakeWord(&p, "ITEMS "))
            break;

        result = 3;
        if (TakeHex(&p, 2) != CONF_ITEMS || !TakeLineEnd(&p))
            break;

        int id = 0;
        for (; id < CONF_ITEMS; id++) {
            *badItem = id;
            if (TakeHex(&p, 2) != id || *p++ != ' ')
                break;
            int len = TakeHex(&p, 4);
            if (len != set->length[id]) {
                if (len >= 0)
                    *badItem = -1; // well formed, but not this firmware's length
                break;
            }
            if (*p++ != ' ')
                break;
            int i = 0;
            for (; i < len; i++) {
                int b = TakeHex(&p, 2);
                if (b < 0)
                    break;
                set->data[set->offset[id] + i] = (BYTE)b;
            }
            if (i < len || !TakeLineEnd(&p))
                break;
        }
        if (id < CONF_ITEMS) {
            result = *badItem < 0 ? 3 : 4;
            break;
        }
        // A file cut short must not pass as a backup.
        result = TakeWord(&p, "END") ? 0 : 4;
    } while (0);

    free(text);
    return result;
}

void BackupConf(BYTE* serial, BYTE* productId) {
    CHAR model[9] = {0};
    int error = 0;
    WCHAR path[128];
    char name[64];

    LogError(L"Start CONF backup!", 0);

    if (!LoadConfApi()) {
        PrintToScreen(1, "SYS_INF.DLL is not available.\n");
        ConfPause();
        return;
    }

    ConfSet* set = (ConfSet*)malloc(sizeof(ConfSet));
    if (set == NULL) {
        PrintToScreen(1, "Failed to allocate buffer!\n");
        ConfPause();
        return;
    }

    if (GetProdSection((CHAR*)model, NULL, NULL, NULL, NULL, NULL, NULL) != 0) {
        PrintToScreen(1, "Could not read the model name.\n");
        free(set);
        ConfPause();
        return;
    }

    PrintToScreen(1, "Reading %d configuration items...\n", CONF_ITEMS);
    int failed = ReadConfSet(set, &error);
    if (failed >= 0) {
        PrintToScreen(1, "Item %02X could not be read (ERR %d).\n", failed, error);
        PrintToScreen(1, "Another firmware layout, or the CONF\nblock is damaged.\nNo backup written.\n");
        free(set);
        ConfPause();
        return;
    }

    ConfFilePath(path, name, "", serial, productId);
    if (SaveConfSet(path, set, model, serial, productId)) {
        PrintToScreen(1, "Saved to SD:\n%s\n\n", name);
        PrintToScreen(1, "Keep a copy off the card. A factory\nreset clears these settings.\n");
    } else {
        PrintToScreen(1, "Error writing the backup to SD card!\n");
    }

    free(set);
    ConfPause();
}

// What a factory reset breaks, with the value every configured Leaf has
// (8 units: AZE0 and ZE1, EU, US and JP). Bytes are in the order SYS_CNF_read returns them.
struct SharedItem {
    BYTE id;
    BYTE length;
    BYTE value[2];
};

const SharedItem sharedItems[] = {
    {0x00, 1, {0x46}},       // body shape
    {0x01, 2, {0x12, 0x3B}}, // vehicle type
    {0x05, 1, {0x01}},       // steering switch
    {0x06, 1, {0x06}},       // HVAC
    {0x08, 1, {0x01}},       // TCU, the NissanConnect gate
    {0x09, 1, {0x04}},       // background
    {0x0A, 1, {0x04}},       // opening animation
    {0x18, 1, {0x01}},
    {0x1C, 1, {0x01}},
    {0x1E, 1, {0x02}},       // drive type
    {0x25, 2, {0x02, 0x1B}},
    {0x26, 2, {0x01, 0x24}},
    {0x27, 2, {0x03, 0x84}},
    {0x28, 2, {0x03, 0xD5}},
    {0x3D, 1, {0x01}}        // antenna 2
};
const int SHARED_COUNT = sizeof(sharedItems) / sizeof(sharedItems[0]);

const int CONF_ITEM_BTNAME = 0x49;
const int CONF_APP_FIRST = 0x4B;
const int CONF_APP_LAST = 0x86;

// The e-NV200 differs from the Leaf in two items.
const BYTE ME0_PRODUCT[4] = {0x14, 0x30, 0x02, 0x81};
const BYTE ME0_BODY = 0x59;
const BYTE ME0_VEHICLE_TYPE[2] = {0x12, 0x3D};

BOOL IsEnv200(const CHAR* model, const BYTE* productId, WORD unitPrefix) {
    return strncmp(model, "QY8202PB", 8) == 0 || memcmp(productId, ME0_PRODUCT, 4) == 0 || unitPrefix == 1084;
}

// Head unit ID prefix to region. Item 45 and the item 02 it must match: EUR 01/03, US 00/01, JPN 01/00.
enum Region { REGION_UNKNOWN, REGION_EUR, REGION_US, REGION_JPN };

Region RegionFromPrefix(WORD prefix) {
    switch (prefix) {
        case 1045: case 1082: case 1084: return REGION_EUR;
        case 1043: case 1080: return REGION_US;
        case 87: return REGION_JPN;
    }
    return REGION_UNKNOWN;
}

const int CONF_ITEM_DEST = 0x02;
const int CONF_ITEM_REGION = 0x45;

// Sets item 45 for the unit's region. Returns the region used, or REGION_UNKNOWN
// when the prefix is unknown or disagrees with item 02.
Region ApplyRegionCode(ConfSet* target, const ConfSet* current, Region region) {
    BYTE dest = current->data[current->offset[CONF_ITEM_DEST]];
    if (region == REGION_EUR && dest == 0x03)
        target->data[target->offset[CONF_ITEM_REGION]] = 0x01;
    else if (region == REGION_US && dest == 0x01)
        target->data[target->offset[CONF_ITEM_REGION]] = 0x00;
    else if (region == REGION_JPN && dest == 0x00)
        target->data[target->offset[CONF_ITEM_REGION]] = 0x01;
    else
        return REGION_UNKNOWN;
    return region;
}

void ApplySharedItems(ConfSet* set, BOOL isEnv200) {
    for (int n = 0; n < SHARED_COUNT; n++) {
        const SharedItem* item = &sharedItems[n];
        memcpy(set->data + set->offset[item->id], item->value, item->length);
    }
    if (isEnv200) {
        set->data[set->offset[0x00]] = ME0_BODY;
        memcpy(set->data + set->offset[0x01], ME0_VEHICLE_TYPE, 2);
    }
    BYTE* name = set->data + set->offset[CONF_ITEM_BTNAME];
    memset(name, 0, set->length[CONF_ITEM_BTNAME]);
    memcpy(name, "MY LEAF", 7);
    for (int id = CONF_APP_FIRST; id <= CONF_APP_LAST; id++)
        memset(set->data + set->offset[id], 0, set->length[id]);
}

void LogHexWide(WCHAR* out, const BYTE* data, int len) {
    const WCHAR* digits = L"0123456789ABCDEF";
    int shown = len > 8 ? 8 : len;
    for (int i = 0; i < shown; i++) {
        *out++ = digits[data[i] >> 4];
        *out++ = digits[data[i] & 0xF];
    }
    if (len > shown) {
        *out++ = L'.';
        *out++ = L'.';
    }
    *out = 0;
}

void LogConfChange(const WCHAR* what, int id, const BYTE* now, const BYTE* then, int len) {
    WCHAR msg[96];
    wsprintf(msg, L"%s item %02X: ", what, id);
    LogHexWide(msg + wcslen(msg), now, len);
    wcscat(msg, L" -> ");
    LogHexWide(msg + wcslen(msg), then, len);
    LogError(msg, id);
}

// Appends a token to a screen buffer, wrapping at CONF_LINE_COLS.
// Returns FALSE once the buffer holds maxLines lines and the token did not fit.
BOOL AddToken(char* text, int* col, int* lines, int maxLines, const char* token) {
    int len = (int)strlen(token);
    int pos = (int)strlen(text);
    if (*col > 0 && *col + 2 + len > CONF_LINE_COLS) {
        if (*lines >= maxLines)
            return FALSE;
        text[pos++] = '\n';
        text[pos] = 0;
        (*lines)++;
        *col = 0;
    }
    if (*col > 0) {
        text[pos++] = ' ';
        text[pos++] = ' ';
        *col += 2;
    }
    strcpy(text + pos, token);
    *col += len;
    return TRUE;
}

void FormatChange(char* token, int id, const BYTE* now, const BYTE* then, int len) {
    char a[2 * 6 + 1];
    char b[2 * 6 + 1];
    int shown = len > 6 ? 6 : len;
    a[PutHex(a, now, shown)] = 0;
    b[PutHex(b, then, shown)] = 0;
    sprintf(token, "%02X:%s%s>%s%s", id, a, len > shown ? ".." : "", b, len > shown ? ".." : "");
}

void UndoReset(BYTE* serial, BYTE* productId) {
    CHAR model[9] = {0};
    CHAR fileModel[9] = {0};
    BYTE fileSerial[4] = {0};
    int error = 0;
    int badItem = -1;
    int id;
    int changed[CONF_ITEMS];
    int changes = 0;
    BOOL fromBackup = FALSE;
    BOOL sdMounted;
    BOOL isEnv200 = FALSE;
    WORD unitPrefix = 0;
    Region region = REGION_UNKNOWN;
    Region regionSet = REGION_UNKNOWN;
    ConfSet* backup;
    WCHAR path[128];
    char name[64];
    char* list = NULL;

    LogError(L"Start UNDO RESET!", 0);

    if (!LoadConfApi()) {
        PrintToScreen(1, "SYS_INF.DLL is not available.\n");
        ConfPause();
        return;
    }

    ConfSet* current = (ConfSet*)malloc(sizeof(ConfSet));
    ConfSet* target = (ConfSet*)malloc(sizeof(ConfSet));
    list = (char*)malloc(1024);
    if (current == NULL || target == NULL || list == NULL) {
        PrintToScreen(1, "Failed to allocate buffer!\n");
        goto done;
    }

    if (GetProdSection((CHAR*)model, NULL, NULL, NULL, NULL, NULL, NULL) != 0) {
        PrintToScreen(1, "Could not read the model name.\n");
        goto done;
    }
    if (strncmp(model, "QY8", 3) != 0) {
        PrintToScreen(1, "UNDO RESET is for a QY8 Leaf or e-NV200.\nThis unit is a %s.\nNothing written.\n", model);
        goto done;
    }
    if (GetUnitIdPrefix(&unitPrefix) != 0)
        unitPrefix = 0;
    region = RegionFromPrefix(unitPrefix);
    isEnv200 = IsEnv200(model, productId, unitPrefix);

    {
        int failed = ReadConfSet(current, &error);
        if (failed >= 0) {
            PrintToScreen(1, "Item %02X could not be read (ERR %d).\n", failed, error);
            PrintToScreen(1, "Another firmware layout, or the CONF\nblock is damaged.\nNothing written.\n");
            goto done;
        }
    }

    // A backup of this unit is the exact undo. Without one, write what every Leaf shares.
    backup = target;
    ConfFilePath(path, name, "", serial, productId);
    switch (LoadConfSet(path, backup, fileModel, fileSerial, &badItem)) {
        case 0:
            fromBackup = TRUE;
            break;
        case 1:
            break;
        case 3:
            PrintToScreen(1, "The backup has another item layout.\nIt comes from different firmware.\nNothing written.\n");
            goto done;
        case 4:
            PrintToScreen(1, "The backup is damaged at item %02X.\nNothing written.\n", badItem);
            goto done;
        default:
            PrintToScreen(1, "%s is not a CONF backup.\nNothing written.\n", name);
            goto done;
    }

    if (fromBackup) {
        if (strcmp(model, fileModel) != 0) {
            PrintToScreen(1, "The backup is from a %s,\nthis unit is a %s.\nNothing written.\n", fileModel, model);
            goto done;
        }
        // The IMMO check keeps its own button.
        memcpy(target->data + target->offset[CONF_ITEM_IMMO], current->data + current->offset[CONF_ITEM_IMMO], current->length[CONF_ITEM_IMMO]);
    } else {
        memcpy(target, current, sizeof(ConfSet));
        ApplySharedItems(target, isEnv200);
        regionSet = ApplyRegionCode(target, current, region);
    }

    for (id = 0; id < CONF_ITEMS; id++) {
        if (memcmp(current->data + current->offset[id], target->data + target->offset[id], current->length[id]) != 0)
            changed[changes++] = id;
    }

    if (fromBackup)
        PrintToScreen(1, "UNDO RESET from the backup on SD\n");
    else
        PrintToScreen(1, "UNDO RESET (%s): no backup on SD,\nusing the values every %s shares\n", model, isEnv200 ? "e-NV200" : "Leaf");
    if (!fromBackup) {
        if (regionSet != REGION_UNKNOWN)
            PrintToScreen(1, "Unit %04d: %s, region code 45 set\n", unitPrefix, regionSet == REGION_EUR ? "EUR" : regionSet == REGION_US ? "US" : "JPN");
        else
            PrintToScreen(1, "region code 45 left as is (unit region unknown)\n");
    }

    {
        // Items 4B..86 are one line when they all change alike.
        BOOL slotsAlike = TRUE;
        int slotChanges = 0;
        for (id = CONF_APP_FIRST; id <= CONF_APP_LAST; id++) {
            BOOL differs = memcmp(current->data + current->offset[id], target->data + target->offset[id], 4) != 0;
            slotChanges += differs;
            if (differs && (memcmp(current->data + current->offset[id], current->data + current->offset[CONF_APP_FIRST], 4) != 0 ||
                            memcmp(target->data + target->offset[id], target->data + target->offset[CONF_APP_FIRST], 4) != 0))
                slotsAlike = FALSE;
        }
        slotsAlike = slotsAlike && slotChanges == CONF_APP_LAST - CONF_APP_FIRST + 1;

        int col = 0, lines = 1, hidden = 0;
        char token[40];
        list[0] = 0;
        for (int n = 0; n < changes; n++) {
            id = changed[n];
            int len = current->length[id];
            BYTE* now = current->data + current->offset[id];
            BYTE* then = target->data + target->offset[id];
            LogConfChange(L"UNDO RESET", id, now, then, len);
            if (slotsAlike && id > CONF_APP_FIRST && id <= CONF_APP_LAST)
                continue;
            if (slotsAlike && id == CONF_APP_FIRST) {
                char a[9], b[9];
                a[PutHex(a, now, 4)] = 0;
                b[PutHex(b, then, 4)] = 0;
                sprintf(token, "4B-86:%s>%s", a, b);
            } else {
                FormatChange(token, id, now, then, len);
            }
            if (hidden > 0 || !AddToken(list, &col, &lines, CONF_LIST_LINES, token))
                hidden++;
        }
        if (changes == 0) {
            PrintToScreen(1, "\nThe unit already holds these values.\nNothing to write.\n");
            goto done;
        }
        PrintToScreen(1, "%d items differ:\n%s\n", changes, list);
        if (hidden > 0)
            PrintToScreen(1, "...and %d more, see leafsdtools.log\n", hidden);
    }

    if (fromBackup && memcmp(serial, fileSerial, 4) != 0)
        PrintToScreen(1, "NOTE: the backup is from serial %02X%02X%02X%02X.\n", fileSerial[0], fileSerial[1], fileSerial[2], fileSerial[3]);
    if (!fromBackup)
        PrintToScreen(1, "Needs a backup (CONF BACKUP on this unit\nbefore a reset), left as is:\n19 1A 2F 32 33 34 37 39 3A 3B 87\n");

    {
        DWORD attrib = GetFileAttributes(L"\\SystemSD");
        sdMounted = attrib != INVALID_FILE_ATTRIBUTES;
    }
    if (!sdMounted)
        PrintToScreen(1, "No SD card: no undo file will be saved.\n");
    PrintToScreen(1, "Touch to write, or wait 10 sec to cancel\n");

    WaitForScreenUntouch();
    Sleep(50);
    WaitForScreenUntouch();
    Sleep(50);

    if (WaitForTouch(10000) == NULL) {
        PrintToScreen(1, "\nNothing written.\n");
        goto done;
    }
    WaitForScreenUntouch();
    Sleep(50);

    ConfFilePath(path, name, "_before", serial, productId);
    if (sdMounted && !SaveConfSet(path, current, model, serial, productId)) {
        PrintToScreen(1, "\nCould not save the current settings\nto SD first. Nothing written.\n");
        goto done;
    }

    {
        int written = 0;
        int failures = 0;
        BYTE* check = (BYTE*)malloc(CONF_MAX_LEN);
        if (check == NULL) {
            PrintToScreen(1, "Failed to allocate buffer!\n");
            goto done;
        }

        InitProdInfMainMenu(false);
        PrintToScreen(1, "Writing %d items\n", changes);
        for (int n = 0; n < changes; n++) {
            id = changed[n];
            int len = current->length[id];
            BYTE* then = target->data + target->offset[id];

            // Each write queues a save of the whole block. Give the queue time to drain.
            int result = -1;
            for (int attempt = 0; attempt < 3 && result != 0; attempt++) {
                if (attempt > 0)
                    Sleep(1000);
                result = pConfWrite(id, then, len);
            }
            Sleep(250);

            memset(check, 0, len);
            if (result != 0 || pConfRead(id, check, len) != 0 || memcmp(check, then, len) != 0) {
                LogError(L"UNDO RESET: item FAIL", id);
                PrintToScreen(1, "\nItem %02X FAIL (ERR %d)\n", id, result);
                failures++;
            } else {
                LogError(L"UNDO RESET: item OK", id);
                PrintToScreen(1, (written + failures) % 16 == 15 ? "%02X\n" : "%02X ", id);
                written++;
            }
        }
        free(check);

        // The last save may still be on its way to flash.
        Sleep(3000);
        LogError(L"UNDO RESET: items written", written);

        if (failures == 0)
            PrintToScreen(1, "\n\n%d items OK, read back.\n", written);
        else
            PrintToScreen(1, "\n\n%d items OK, %d FAIL.\n", written, failures);
        if (sdMounted)
            PrintToScreen(1, "Old settings: %s\nTo undo: rename it to the plain name,\nrun UNDO RESET again.\n", name);
    }

done:
    free(current);
    free(target);
    free(list);
    ConfPause();
}
