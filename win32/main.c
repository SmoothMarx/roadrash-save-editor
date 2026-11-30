/*
 * Road Rash save editor - native Win32 (no runtime dependencies).
 *
 * Format: 160-byte .RRS, magic 0xCAFEDEAD at 0x04, cash u32 at 0x10,
 * active bike byte at 0x0C, name at 0x14 (28 bytes, NUL padded).
 * The 32-bit checksum at 0x00 covers bytes 0x04..0x9F; the game rejects the
 * file as "a bogus Road Rash Save file" when it does not match.
 */
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "rrs_core.h"

#define APP_TITLE      L"Road Rash save editor"
#define SAVE_SIZE      160
#define TAG            0xCAFEDEADu
#define OFF_CKSUM      0x00
#define OFF_MAGIC      0x04
#define OFF_BIKE       0x0C
#define OFF_CASH       0x10
#define OFF_NAME       0x14
#define NAME_LEN       20  /* 0x14..0x27; 0x28..0x2F are game state */

#define C_BG        RGB(0xF4, 0xF5, 0xF7)
#define C_CARD      RGB(0xFF, 0xFF, 0xFF)
#define C_BORDER    RGB(0xDF, 0xE3, 0xEA)
#define C_HEADER    RGB(0x14, 0x18, 0x1F)
#define C_ACCENT    RGB(0xE2, 0x40, 0x1F)
#define C_TEXT      RGB(0x1A, 0x1D, 0x23)
#define C_MUTED     RGB(0x6B, 0x72, 0x80)
#define C_OK        RGB(0x1E, 0x7A, 0x46)
#define C_WARN      RGB(0xB4, 0x53, 0x0A)
#define C_HEXBG     RGB(0x0F, 0x13, 0x18)
#define C_HEXFG     RGB(0xD7, 0xDE, 0xE8)

#define ID_OPEN    1001
#define ID_SAVE    1002
#define ID_REVERT  1003
#define ID_NAME    1004
#define ID_CASH    1005
#define ID_BIKE    1006
#define ID_HEX     1007
#define ID_MAXCASH 1008

typedef struct { int id; const char *name; } BikeName;

/* bike ids proven against saves written by the game itself */
static const BikeName kBikes[] = {
    {0x00, "Banzai"},
    {0x03, "Killer Rat"},
    {0x0D, "Perro Grande"},
    {0x0E, "Stiletto"},
};

static HWND   g_main, g_open, g_save, g_revert, g_name, g_cash, g_bike, g_hex, g_max;
static HFONT  g_font, g_fontBold, g_fontSmall, g_fontMono, g_fontTitle;
static HBRUSH g_brEdit, g_brHex, g_brBg;
static HICON  g_icon;
static int    g_dpi = 96;
static int    g_hoverOpen, g_hoverSave, g_hoverRevert;

static wchar_t g_path[MAX_PATH];
static uint8_t g_orig[SAVE_SIZE];
static uint8_t g_work[SAVE_SIZE];
static int     g_loaded = 0;
static int     g_busy = 0;

static const wchar_t *kKnownHint =
    L"Name, cash and bike are proven offsets. Bytes 0x30-0x9F hold track "
    L"records and are never touched.";

/* ---------------------------------------------------------------- utils */
static int S(int v) { return MulDiv(v, g_dpi, 96); }

static HFONT make_font(int pt, int bold, const wchar_t *face) {
    LOGFONTW lf = {0};
    lf.lfHeight = -MulDiv(pt, g_dpi, 72);
    lf.lfWeight = bold ? FW_SEMIBOLD : FW_NORMAL;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy(lf.lfFaceName, face, LF_FACESIZE - 1);
    return CreateFontIndirectW(&lf);
}

static int dpi_of(HWND hwnd) {
    typedef UINT (WINAPI *PFN)(HWND);
    HMODULE u = GetModuleHandleW(L"user32.dll");
    PFN fn = (PFN)(void *)GetProcAddress(u, "GetDpiForWindow");
    if (fn) { UINT d = fn(hwnd); if (d >= 72 && d <= 480) return (int)d; }
    HDC dc = GetDC(NULL);
    int d = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    return (d >= 72 && d <= 480) ? d : 96;
}


static void finish_paint(HDC dc, const RECT *rc) {
    (void)dc; (void)rc;
}

static void round_card(HDC dc, RECT r, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, S(10), S(10));
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

static void fill_rect(HDC dc, RECT r, COLORREF c) {
    HBRUSH br = CreateSolidBrush(c);
    FillRect(dc, &r, br);
    DeleteObject(br);
}

/* ---------------------------------------------------------- file format */
static int load_save(const wchar_t *path, wchar_t *err, size_t errc) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        swprintf(err, errc, L"Cannot open the file (%lu).", GetLastError());
        return 0;
    }
    DWORD got = 0;
    uint8_t buf[SAVE_SIZE + 1];
    BOOL ok = ReadFile(f, buf, sizeof(buf), &got, NULL);
    CloseHandle(f);
    if (!ok) { swprintf(err, errc, L"Cannot read the file."); return 0; }
    if (got != SAVE_SIZE) {
        swprintf(err, errc, L"Road Rash saves are exactly %d bytes; this file is %lu.",
                 SAVE_SIZE, got);
        return 0;
    }
    if (rrs_read32(buf, OFF_MAGIC) != TAG) {
        swprintf(err, errc, L"This is not a Road Rash save (header 0x%08lX).",
                 (unsigned long)rrs_read32(buf, OFF_MAGIC));
        return 0;
    }
    memcpy(g_orig, buf, SAVE_SIZE);
    memcpy(g_work, buf, SAVE_SIZE);
    g_loaded = 1;
    return 1;
}

static void name_from_bytes(const uint8_t *b, wchar_t *out, int cap) {
    int i = 0;
    while (i < NAME_LEN - 1 && b[OFF_NAME + i] && i < cap - 1) {
        out[i] = (wchar_t)b[OFF_NAME + i];
        i++;
    }
    out[i] = 0;
}

static void name_to_bytes(const wchar_t *in, uint8_t *out) {
    int i = 0;
    for (; i < NAME_LEN - 1 && in[i]; i++) {
        wchar_t c = in[i];
        out[OFF_NAME + i] = (c > 32 && c < 127) ? (uint8_t)c : (uint8_t)'_';
    }
    for (; i < NAME_LEN; i++) out[OFF_NAME + i] = 0;
}

static void rebuild_work(void) {
    wchar_t buf[128];
    memcpy(g_work, g_orig, SAVE_SIZE);

    GetWindowTextW(g_cash, buf, 128);
    uint64_t cash = _wcstoui64(buf, NULL, 10);
    if (cash > 0xFFFFFFFFull) cash = 0xFFFFFFFFull;
    rrs_write32(g_work, OFF_CASH, (uint32_t)cash);

    GetWindowTextW(g_name, buf, 128);
    name_to_bytes(buf, g_work);

    int sel = (int)SendMessageW(g_bike, CB_GETCURSEL, 0, 0);
    if (sel >= 0) {
        LRESULT id = SendMessageW(g_bike, CB_GETITEMDATA, sel, 0);
        if (id >= 0 && id <= 255) g_work[OFF_BIKE] = (uint8_t)id;
    }
}

static void hex_dump(wchar_t *out, size_t cap) {
    size_t used = 0;
    for (int row = 0; row < 10; row++) {
        int off = row * 16;
        used += swprintf(out + used, cap - used, L"%04X  ", off);
        for (int c = 0; c < 16; c++) {
            used += swprintf(out + used, cap - used, L"%02X ", g_work[off + c]);
            if (c == 7) used += swprintf(out + used, cap - used, L" ");
        }
        used += swprintf(out + used, cap - used, L" ");
        for (int c = 0; c < 16; c++) {
            uint8_t v = g_work[off + c];
            out[used++] = (v >= 32 && v < 127) ? (wchar_t)v : L'.';
        }
        out[used++] = L'\r';
        out[used++] = L'\n';
    }
    out[used] = 0;
}

/* ------------------------------------------------------------- controls */
static HWND make_button(HWND parent, int id, const wchar_t *text) {
    HWND h = CreateWindowExW(0, L"BUTTON", text,
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                             0, 0, 10, 10, parent, (HMENU)(INT_PTR)id,
                             GetModuleHandleW(NULL), NULL);
    return h;
}

static HWND make_edit(HWND parent, int id, DWORD extra) {
    return CreateWindowExW(0, L"EDIT", L"",
                           WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_LEFT | extra,
                           0, 0, 10, 10, parent, (HMENU)(INT_PTR)id,
                           GetModuleHandleW(NULL), NULL);
}

static void add_bike_item(int id) {
    wchar_t text[96];
    const char *name = NULL;
    for (size_t i = 0; i < sizeof(kBikes) / sizeof(kBikes[0]); i++)
        if (kBikes[i].id == id) { name = kBikes[i].name; break; }
    if (name) {
        wchar_t wname[64];
        MultiByteToWideChar(CP_ACP, 0, name, -1, wname, 64);
        swprintf(text, 96, L"0x%02X   %ls", id, wname);
    } else {
        swprintf(text, 96, L"0x%02X   (not catalogued)", id);
    }
    int idx = (int)SendMessageW(g_bike, CB_ADDSTRING, 0, (LPARAM)text);
    SendMessageW(g_bike, CB_SETITEMDATA, idx, (LPARAM)id);
}

static void fill_form_from_work(void) {
    wchar_t name[64], cash[32];
    g_busy = 1;
    name_from_bytes(g_work, name, 64);
    SetWindowTextW(g_name, name);
    swprintf(cash, 32, L"%lu", (unsigned long)rrs_read32(g_work, OFF_CASH));
    SetWindowTextW(g_cash, cash);

    SendMessageW(g_bike, CB_RESETCONTENT, 0, 0);
    int bike = g_work[OFF_BIKE];
    int have = 0;
    for (size_t i = 0; i < sizeof(kBikes) / sizeof(kBikes[0]); i++) {
        add_bike_item(kBikes[i].id);
        if (kBikes[i].id == bike) have = 1;
    }
    if (!have) add_bike_item(bike);
    for (int i = 0; i < (int)SendMessageW(g_bike, CB_GETCOUNT, 0, 0); i++) {
        if ((int)SendMessageW(g_bike, CB_GETITEMDATA, i, 0) == bike) {
            SendMessageW(g_bike, CB_SETCURSEL, i, 0);
            break;
        }
    }
    g_busy = 0;
}

static void refresh_view(void) {
    wchar_t dump[16384];
    hex_dump(dump, 16384);
    SetWindowTextW(g_hex, dump);
    InvalidateRect(g_main, NULL, FALSE);
}

static void set_status_line(wchar_t *out, size_t cap, COLORREF *colour) {
    if (!g_loaded) {
        wcscpy(out, L"Open a .RRS file to begin.");
        *colour = C_MUTED;
        return;
    }
    rebuild_work();
    uint32_t computed = rrs_checksum(g_work);
    uint32_t stored = rrs_read32(g_orig, OFF_CKSUM);
    int dirty = memcmp(g_work, g_orig, SAVE_SIZE) != 0;

    if (dirty) {
        swprintf(out, cap, L"Unsaved changes - Save writes checksum 0x%08lX so the game accepts the file",
                 (unsigned long)computed);
        *colour = C_WARN;
    } else if (computed != stored) {
        swprintf(out, cap, L"Checksum stale (file says 0x%08lX, bytes say 0x%08lX) - Save repairs it",
                 (unsigned long)stored, (unsigned long)computed);
        *colour = C_WARN;
    } else {
        swprintf(out, cap, L"Checksum verified 0x%08lX - the game will load this file",
                 (unsigned long)stored);
        *colour = C_OK;
    }
}

/* ------------------------------------------------------------- painting */
static void draw_button(const DRAWITEMSTRUCT *di) {
    int hover = 0;
    COLORREF bg, border, fg;
    int primary = (di->CtlID == ID_SAVE);

    if (di->CtlID == ID_OPEN) hover = g_hoverOpen;
    if (di->CtlID == ID_SAVE) hover = g_hoverSave;
    if (di->CtlID == ID_REVERT) hover = g_hoverRevert;

    if (primary) {
        bg = (di->itemState & ODS_SELECTED) ? RGB(0xB8, 0x30, 0x15)
             : hover ? RGB(0xEF, 0x54, 0x31) : C_ACCENT;
        border = bg;
        fg = RGB(255, 255, 255);
    } else if (di->CtlID == ID_OPEN) {
        bg = (di->itemState & ODS_SELECTED) ? RGB(0x2C, 0x33, 0x42)
             : hover ? RGB(0x2C, 0x33, 0x42) : RGB(0x1E, 0x24, 0x2F);
        border = hover ? RGB(0x55, 0x60, 0x74) : RGB(0x39, 0x41, 0x4F);
        fg = RGB(0xF2, 0xF4, 0xF8);
    } else {
        bg = (di->itemState & ODS_SELECTED) ? RGB(0xE9, 0xEC, 0xF2)
             : hover ? RGB(0xF2, 0xF4, 0xF8) : C_CARD;
        border = hover ? RGB(0xB9, 0xC0, 0xCC) : C_BORDER;
        fg = C_TEXT;
    }
    if (di->itemState & ODS_DISABLED) {
        bg = RGB(0xEE, 0xF0, 0xF3);
        border = C_BORDER;
        fg = RGB(0xA2, 0xA9, 0xB5);
    }

    SetBkMode(di->hDC, TRANSPARENT);
    RECT r = di->rcItem;
    HBRUSH br = CreateSolidBrush(bg);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(di->hDC, br), op = SelectObject(di->hDC, pen);
    RoundRect(di->hDC, r.left, r.top, r.right, r.bottom, S(7), S(7));
    SelectObject(di->hDC, ob);
    SelectObject(di->hDC, op);
    DeleteObject(br);
    DeleteObject(pen);

    wchar_t text[64];
    GetWindowTextW(di->hwndItem, text, 64);
    SelectObject(di->hDC, g_fontBold);
    SetTextColor(di->hDC, fg);
    DrawTextW(di->hDC, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if ((di->itemState & ODS_FOCUS) && !(di->itemState & ODS_NOFOCUSRECT)) {
        RECT f = r;
        InflateRect(&f, -S(3), -S(3));
        DrawFocusRect(di->hDC, &f);
    }
}

static void layout(void) {
    RECT rc;
    GetClientRect(g_main, &rc);
    int w = rc.right, h = rc.bottom;
    int pad = S(24), hdr = S(96);

    MoveWindow(g_open, w - pad - S(118), S(30), S(118), S(36), TRUE);

    int cardTop = hdr + S(20);
    int x = pad + S(18), y = cardTop + S(46);
    int nameW = (w - pad * 2 - S(36)) / 2;

    MoveWindow(g_name, x, y, nameW, S(30), TRUE);
    MoveWindow(g_cash, x + nameW + S(24), y, S(160), S(30), TRUE);
    MoveWindow(g_max,  x + nameW + S(24) + S(160) + S(8), y + S(4), S(46), S(22), TRUE);

    int y2 = y + S(66);
    MoveWindow(g_bike, x, y2, S(280), S(200), TRUE);

    int hexTop = cardTop + S(228);
    MoveWindow(g_hex, pad + S(6), hexTop, w - (pad + S(6)) * 2, h - hexTop - S(74), TRUE);

    int by = h - S(24) - S(38);
    MoveWindow(g_revert, w - pad - S(150) - S(12) - S(110), by, S(110), S(38), TRUE);
    MoveWindow(g_save, w - pad - S(150), by, S(150), S(38), TRUE);
}

static void paint(HDC dc0, const RECT *update) {
    RECT rc;
    GetClientRect(g_main, &rc);
    HDC dc = CreateCompatibleDC(dc0);
    HBITMAP bmp = CreateCompatibleBitmap(dc0, rc.right, rc.bottom);
    HGDIOBJ ob = SelectObject(dc, bmp);

    int w = rc.right, h = rc.bottom;
    int pad = S(24), hdr = S(96);

    fill_rect(dc, rc, C_BG);
    fill_rect(dc, (RECT){0, 0, w, hdr}, C_HEADER);
    fill_rect(dc, (RECT){0, 0, S(6), hdr}, C_ACCENT);

    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_fontTitle);
    SetTextColor(dc, RGB(255, 255, 255));
    RECT tr = {pad, S(20), w - pad - S(150), S(60)};
    DrawTextW(dc, L"Road Rash Save Editor", -1, &tr, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    SelectObject(dc, g_fontSmall);
    SetTextColor(dc, RGB(0x9A, 0xA3, 0xB2));
    RECT sr = {pad, S(56), w - pad - S(150), S(84)};
    if (g_loaded) {
        wchar_t line[MAX_PATH + 64];
        swprintf(line, MAX_PATH + 64, L"%ls   -   %d bytes", g_path, SAVE_SIZE);
        DrawTextW(dc, line, -1, &sr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_VCENTER);
    } else {
        DrawTextW(dc, L"No save loaded - open a .RRS file, or drag one onto this window",
                  -1, &sr, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    }

    int cardTop = hdr + S(20);
    RECT card1 = {pad, cardTop, w - pad, cardTop + S(196)};
    round_card(dc, card1, C_CARD, C_BORDER);

    SelectObject(dc, g_fontBold);
    SetTextColor(dc, C_MUTED);
    RECT lab = {pad + S(18), cardTop + S(14), w - pad, cardTop + S(32)};
    DrawTextW(dc, L"PROFILE", -1, &lab, DT_LEFT | DT_SINGLELINE);

    SelectObject(dc, g_fontSmall);
    int x = pad + S(18), y = cardTop + S(46);
    int nameW = (w - pad * 2 - S(36)) / 2;
    RECT l1 = {x, y - S(20), x + nameW, y - S(2)};
    DrawTextW(dc, L"Player name", -1, &l1, DT_LEFT | DT_SINGLELINE);
    RECT l2 = {x + nameW + S(24), y - S(20), x + nameW + S(24) + S(160), y - S(2)};
    DrawTextW(dc, L"Cash ($)", -1, &l2, DT_LEFT | DT_SINGLELINE);

    int y2 = y + S(66);
    RECT l3 = {x, y2 - S(20), x + S(280), y2 - S(2)};
    DrawTextW(dc, L"Bike (byte 0x0C)", -1, &l3, DT_LEFT | DT_SINGLELINE);
    RECT hint = {x + S(296), y2 - S(2), w - pad - S(18), y2 + S(26)};
    DrawTextW(dc, L"Only ids proven from real saves are named.", -1, &hint,
              DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

    /* read-only: progression header bytes */
    SelectObject(dc, g_fontSmall);
    SetTextColor(dc, C_MUTED);
    RECT hl = {x, y2 + S(40), x + S(150), y2 + S(58)};
    DrawTextW(dc, L"Header 0x08-0x0F", -1, &hl, DT_LEFT | DT_SINGLELINE);
    wchar_t hdrHex[64];
    swprintf(hdrHex, 64, L"%02X %02X %02X %02X   %02X %02X %02X %02X",
             g_work[0x08], g_work[0x09], g_work[0x0A], g_work[0x0B],
             g_work[0x0C], g_work[0x0D], g_work[0x0E], g_work[0x0F]);
    SelectObject(dc, g_fontMono);
    SetTextColor(dc, C_TEXT);
    RECT hv = {x + S(150), y2 + S(36), w - pad, y2 + S(58)};
    DrawTextW(dc, hdrHex, -1, &hv, DT_LEFT | DT_SINGLELINE);

    /* input borders */
    HPEN penBorder = CreatePen(PS_SOLID, 1, C_BORDER);
    HGDIOBJ opn = SelectObject(dc, penBorder);
    HGDIOBJ obr = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RECT e1 = {x - S(5), y - S(5), x + nameW + S(5), y + S(35)};
    RoundRect(dc, e1.left, e1.top, e1.right, e1.bottom, S(6), S(6));
    int cx = x + nameW + S(24);
    RECT e2 = {cx - S(5), y - S(5), cx + S(160) + S(5), y + S(35)};
    RoundRect(dc, e2.left, e2.top, e2.right, e2.bottom, S(6), S(6));
    SelectObject(dc, obr);
    SelectObject(dc, opn);
    DeleteObject(penBorder);

    int hexTop = cardTop + S(228);
    RECT capt = {pad + S(6), hexTop - S(24), w - pad, hexTop - S(4)};
    SelectObject(dc, g_fontBold);
    SetTextColor(dc, C_MUTED);
    DrawTextW(dc, L"FILE CONTENT - 160 BYTES", -1, &capt, DT_LEFT | DT_SINGLELINE);

    wchar_t status[512];
    COLORREF sc;
    set_status_line(status, 512, &sc);
    SelectObject(dc, g_fontSmall);
    HBRUSH dotBr = CreateSolidBrush(sc);
    HGDIOBJ od = SelectObject(dc, dotBr);
    HGDIOBJ odp = SelectObject(dc, GetStockObject(NULL_PEN));
    int dotY = h - S(24) - S(38) + S(19);
    Ellipse(dc, pad, dotY - S(4), pad + S(9), dotY + S(5));
    SelectObject(dc, od);
    SelectObject(dc, odp);
    DeleteObject(dotBr);

    SetTextColor(dc, sc);
    RECT st = {pad + S(18), h - S(24) - S(38), w - pad - S(300), h - S(24)};
    DrawTextW(dc, status, -1, &st, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    if (!g_loaded) {
        SetTextColor(dc, C_MUTED);
        RECT h2 = {pad, h - S(70), w - pad, h - S(52)};
        DrawTextW(dc, kKnownHint, -1, &h2, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    BitBlt(dc0, 0, 0, w, h, dc, 0, 0, SRCCOPY);
    SelectObject(dc, ob);
    DeleteObject(bmp);
    DeleteDC(dc);
    finish_paint(dc0, update);
}

/* --------------------------------------------------------------- actions */

static int try_load(const wchar_t *path) {
    wchar_t err[256];
    if (!load_save(path, err, 256)) {
        MessageBoxW(g_main, err, APP_TITLE, MB_ICONWARNING | MB_OK);
        return 0;
    }
    wcscpy(g_path, path);
    fill_form_from_work();
    refresh_view();
    EnableWindow(g_save, TRUE);
    EnableWindow(g_revert, TRUE);
    return 1;
}

static void do_open(void) {
    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW ofn = {0};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_main;
    ofn.lpstrFilter = L"Road Rash save (*.rrs)\0*.rrs;*.RRS\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    ofn.lpstrTitle = L"Open a Road Rash save";
    if (!GetOpenFileNameW(&ofn)) return;
    try_load(file);
}

static int write_file(const wchar_t *path, const uint8_t *data) {
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD wrote = 0;
    BOOL ok = WriteFile(f, data, SAVE_SIZE, &wrote, NULL) && wrote == SAVE_SIZE;
    CloseHandle(f);
    return ok;
}

static void do_save(void) {
    if (!g_loaded) return;
    rebuild_work();
    rrs_write32(g_work, OFF_CKSUM, rrs_checksum(g_work));

    wchar_t bak[MAX_PATH + 8];
    swprintf(bak, MAX_PATH + 8, L"%ls.bak", g_path);
    if (GetFileAttributesW(bak) == INVALID_FILE_ATTRIBUTES) {
        CopyFileW(g_path, bak, FALSE);
    }
    if (!write_file(g_path, g_work)) {
        wchar_t msg[320];
        swprintf(msg, 320, L"Could not write the file (%lu).\n\n"
                           L"If the game or Steam is running, close it and try again.",
                 GetLastError());
        MessageBoxW(g_main, msg, APP_TITLE, MB_ICONERROR | MB_OK);
        return;
    }
    memcpy(g_orig, g_work, SAVE_SIZE);
    refresh_view();
    wchar_t msg[400];
    swprintf(msg, 400, L"Saved.\n\nChecksum 0x%08lX - the game will load this file.\n"
                       L"Original copy kept as:\n%ls",
             (unsigned long)rrs_read32(g_work, OFF_CKSUM), bak);
    MessageBoxW(g_main, msg, APP_TITLE, MB_ICONINFORMATION | MB_OK);
}

/* --------------------------------------------------------------- window */
static LRESULT CALLBACK btn_proc(HWND h, UINT m, WPARAM wp, LPARAM lp,
                                 UINT_PTR id, DWORD_PTR ref) {
    (void)id;
    switch (m) {
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        int *flag = (int *)ref;
        if (!*flag) { *flag = 1; InvalidateRect(h, NULL, FALSE); }
        break;
    }
    case WM_MOUSELEAVE:
        if (ref) { *(int *)ref = 0; InvalidateRect(h, NULL, FALSE); }
        break;
    }
    return DefSubclassProc(h, m, wp, lp);
}

static void on_command(WPARAM wp) {
    int id = LOWORD(wp), code = HIWORD(wp);
    switch (id) {
    case ID_OPEN:   if (code == BN_CLICKED) do_open(); break;
    case ID_SAVE:   if (code == BN_CLICKED) do_save(); break;
    case ID_REVERT:
        if (code == BN_CLICKED && g_loaded) {
            memcpy(g_work, g_orig, SAVE_SIZE);
            fill_form_from_work();
            refresh_view();
        }
        break;
    case ID_MAXCASH:
        if (code == BN_CLICKED) SetWindowTextW(g_cash, L"4294967295");
        break;
    case ID_NAME:
    case ID_CASH:
        if (code == EN_CHANGE && !g_busy && g_loaded) {
            rebuild_work();
            refresh_view();
        }
        break;
    case ID_BIKE:
        if (code == CBN_SELCHANGE && !g_busy && g_loaded) {
            rebuild_work();
            refresh_view();
        }
        break;
    }
}

static LRESULT CALLBACK wnd_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_CREATE: {
        g_dpi = dpi_of(h);
        g_font     = make_font(10, 0, L"Segoe UI");
        g_fontBold = make_font(10, 1, L"Segoe UI");
        g_fontSmall = make_font(8, 0, L"Segoe UI");
        g_fontTitle = make_font(20, 1, L"Segoe UI");
        g_fontMono = make_font(9, 0, L"Consolas");
        g_brEdit = CreateSolidBrush(C_CARD);
        g_brHex = CreateSolidBrush(C_HEXBG);
        g_brBg = CreateSolidBrush(C_BG);

        g_open   = make_button(h, ID_OPEN, L"Open .RRS");
        g_save   = make_button(h, ID_SAVE, L"Save");
        g_revert = make_button(h, ID_REVERT, L"Revert");
        g_max    = make_button(h, ID_MAXCASH, L"Max");

        g_name = make_edit(h, ID_NAME, ES_AUTOHSCROLL);
        g_cash = make_edit(h, ID_CASH, ES_NUMBER | ES_AUTOHSCROLL);

        g_bike = CreateWindowExW(0, L"COMBOBOX", L"",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                     CBS_DROPDOWNLIST | WS_VSCROLL,
                                 0, 0, 10, 200, h, (HMENU)ID_BIKE,
                                 GetModuleHandleW(NULL), NULL);

        g_hex = CreateWindowExW(0, L"EDIT", L"",
                                WS_CHILD | WS_VISIBLE | ES_MULTILINE |
                                    ES_READONLY | WS_VSCROLL | ES_NOHIDESEL,
                                0, 0, 10, 10, h, (HMENU)ID_HEX,
                                GetModuleHandleW(NULL), NULL);

        SendMessageW(g_name, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(g_cash, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(g_bike, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(g_hex,  WM_SETFONT, (WPARAM)g_fontMono, TRUE);
        SendMessageW(g_open, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
        SendMessageW(g_save, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
        SendMessageW(g_revert, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
        SendMessageW(g_max, WM_SETFONT, (WPARAM)g_fontSmall, TRUE);

        SendMessageW(g_cash, EM_SETLIMITTEXT, 10, 0);
        SendMessageW(g_name, EM_SETLIMITTEXT, 20, 0);

        SetWindowSubclass(g_open, btn_proc, 1, (DWORD_PTR)&g_hoverOpen);
        SetWindowSubclass(g_save, btn_proc, 2, (DWORD_PTR)&g_hoverSave);
        SetWindowSubclass(g_revert, btn_proc, 3, (DWORD_PTR)&g_hoverRevert);

        EnableWindow(g_save, FALSE);
        EnableWindow(g_revert, FALSE);
        DragAcceptFiles(h, TRUE);
        layout();
        return 0;
    }
    case WM_COMMAND:
        on_command(wp);
        return 0;
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) layout();
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = S(720);
        mm->ptMinTrackSize.y = S(600);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        paint(dc, &ps.rcPaint);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *di = (DRAWITEMSTRUCT *)lp;
        if (di->CtlType == ODT_BUTTON) { draw_button(di); return TRUE; }
        break;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetBkColor(dc, C_CARD);
        SetTextColor(dc, C_TEXT);
        return (LRESULT)g_brEdit;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wp;
        HWND ctl = (HWND)lp;
        if (ctl == g_hex) {
            SetBkColor(dc, C_HEXBG);
            SetTextColor(dc, C_HEXFG);
            return (LRESULT)g_brHex;
        }
        SetBkColor(dc, C_CARD);
        SetTextColor(dc, C_TEXT);
        return (LRESULT)g_brEdit;
    }
    case WM_DROPFILES: {
        wchar_t file[MAX_PATH];
        HDROP drop = (HDROP)wp;
        if (DragQueryFileW(drop, 0, file, MAX_PATH)) try_load(file);
        DragFinish(drop);
        return 0;
    }
    case WM_KEYDOWN:
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            if (wp == 'O') { do_open(); return 0; }
            if (wp == 'S' && g_loaded) { do_save(); return 0; }
        }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void apply_dark_titlebar(HWND h) {
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    typedef HRESULT (WINAPI *PFSET)(HWND, DWORD, LPCVOID, DWORD);
    PFSET set = (PFSET)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute");
    if (set) {
        BOOL on = TRUE;
        set(h, 20, &on, sizeof(on));   /* DWMWA_USE_IMMERSIVE_DARK_MODE */
        set(h, 19, &on, sizeof(on));   /* same, pre-20H1 */
    }
    FreeLibrary(dwm);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev; (void)cmd;
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    typedef BOOL (WINAPI *PFNDPI)(HANDLE);
    HMODULE u = GetModuleHandleW(L"user32.dll");
    PFNDPI setCtx = (PFNDPI)(void *)GetProcAddress(u, "SetProcessDpiAwarenessContext");
    if (setCtx) setCtx((HANDLE)-4 /* PER_MONITOR_AWARE_V2 */);
    else SetProcessDPIAware();

    g_icon = (HICON)LoadImageW(GetModuleHandleW(NULL), L"APPICON", IMAGE_ICON,
                               0, 0, LR_DEFAULTSIZE | LR_SHARED);

    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.hIcon = g_icon;
    wc.hIconSm = g_icon;
    wc.lpszClassName = L"RRSE_WINDOW";
    RegisterClassExW(&wc);

    int dpi = dpi_of(NULL);
    g_dpi = dpi;
    int w = MulDiv(880, dpi, 96), h = MulDiv(720, dpi, 96);
    int scrW = GetSystemMetrics(SM_CXSCREEN), scrH = GetSystemMetrics(SM_CYSCREEN);
    g_main = CreateWindowExW(0, L"RRSE_WINDOW", APP_TITLE,
                             WS_OVERLAPPEDWINDOW,
                             (scrW - w) / 2, (scrH - h) / 2, w, h,
                             NULL, NULL, inst, NULL);
    if (!g_main) return 1;

    apply_dark_titlebar(g_main);
    ShowWindow(g_main, show);
    UpdateWindow(g_main);

    if (cmd && *cmd) {
        wchar_t path[MAX_PATH];
        wcsncpy(path, cmd, MAX_PATH - 1);
        path[MAX_PATH - 1] = 0;
        size_t len = wcslen(path);
        if (len >= 2 && path[0] == L'"' && path[len - 1] == L'"') {
            memmove(path, path + 1, (len - 2) * sizeof(wchar_t));
            path[len - 2] = 0;
        }
        try_load(path);
    }

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(g_main, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return (int)msg.wParam;
}
