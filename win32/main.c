/*
 * Road Rash Game Save Editor - native Win32 (no runtime dependencies).
 *
 * Format: 160-byte .RRS, magic 0xCAFEDEAD at 0x04, cash u32 at 0x10,
 * active bike byte at 0x0C, name at 0x14 (20 bytes, NUL padded).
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
#include <mmsystem.h>
#include <shellapi.h>
#include <commdlg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include <objbase.h>
#include <objidl.h>
#include <gdiplus.h>

#include "rrs_core.h"

#define APP_TITLE      L"Road Rash Game Save Editor"
#define SAVE_SIZE      160
#define TAG            0xCAFEDEADu
#define OFF_CKSUM      0x00
#define OFF_MAGIC      0x04
#define OFF_CHAR       0x09
#define OFF_LEVEL      0x0A
#define OFF_RACES      0x0B
#define OFF_WEAPON     0x4D   /* candidate only - see docs */
#define OFF_BIKE       0x0C
#define OFF_CASH       0x10
#define OFF_NAME       0x14
#define NAME_LEN       20  /* 0x14..0x27; 0x28..0x2F are game state */

#define C_BG        RGB(0xF4, 0xF5, 0xF7)
#define C_CARD      RGB(0xFF, 0xFF, 0xFF)
#define C_BORDER    RGB(0xDF, 0xE3, 0xEA)
#define C_DARK      RGB(0x14, 0x18, 0x1F)
#define C_ACCENT    RGB(0xE2, 0x40, 0x1F)
#define C_TEXT      RGB(0x1A, 0x1D, 0x23)
#define C_MUTED     RGB(0x6B, 0x72, 0x80)
#define C_OK        RGB(0x1E, 0x7A, 0x46)
#define C_WARN      RGB(0xB4, 0x53, 0x0A)

#define ID_OPEN    1001
#define ID_SAVE    1002
#define ID_REVERT  1003
#define ID_NAME    1004
#define ID_CASH    1005
#define ID_BIKE    1006
#define ID_BACKUP  1007
#define ID_MAXCASH 1008
#define ID_CHAR    1009
#define ID_LEVEL   1010
#define ID_NEW     1011
#define ID_WEAPON  1012

/* item data for a class header row inside the bike list */
#define BIKE_SEP   (-1)

#define BANNER_H_DESIGN 200

typedef struct { int id; const char *name; } BikeName;

/* The game's own 15-bike table (road-sdl2-rash 0x65c390) - the save byte
 * 0x0C is the index into it, which is why the ids look shuffled. Here the
 * bikes are listed the way a player shops: rat bikes first, then sport, then
 * super, cheapest/slowest first inside each class, with the engine size in
 * the label. The id in each row is the byte that goes into the save. */
static const BikeName kBikes[] = {
    /* rat bikes */
    {0x04, "Perro Pico (125cc)"},
    {0x02, "Kamikaze ZYX 250 (250cc)"},
    {0x01, "Corsair Swallow (400cc)"},
    {0x00, "Banzai Sport 450 (450cc)"},
    {0x03, "Killer Rat (500cc)"},
    /* sport bikes */
    {0x0D, "Perro Grande (250cc)"},
    {0x0E, "Stiletto Aggressore (600cc)"},
    {0x0C, "Kamikaze ZYX 750 (750cc)"},
    {0x0A, "Diablo Vampiro (750cc)"},
    {0x0B, "DMG M10 (1000cc)"},
    /* super bikes */
    {0x06, "Corsair Raven N (600cc)"},
    {0x08, "Kamikaze ZYX 750N (750cc)"},
    {0x05, "Banzai Super Sport (750/1100cc)"},
    {0x09, "Stiletto Assassino N (900cc)"},
    {0x07, "Diablo Vipera N (1000cc)"},
};

/* Class headers drawn into the bike list: position in kBikes + caption. */
static const struct { int at; const char *label; } kBikeSeps[] = {
    {0,  "RAT BIKES"},
    {5,  "SPORT BIKES"},
    {10, "SUPER BIKES"},
};

/* Character ids, from the game's own 8-entry table at 0x657040. The save byte
 * 0x09 is the table index + 1: eight fresh careers handed over (Axle ..
 * Teflon Mike) read 01..08 in exactly this order. */
/* Level: save byte 0x0A, zero based. Eight fresh careers read 0 (level 1),
 * the career Pedro calls "level 3" reads 2, and it does not move when you
 * race - it only moves when you are promoted. */
static const BikeName kLevels[] = {
    {0, "Level 1"},
    {1, "Level 2"},
    {2, "Level 3"},
    {3, "Level 4"},
    {4, "Level 5"},
};

/* EXPERIMENT: byte 0x4D, "start the next race with a weapon". "No" is kept
 * alongside "Yes" on purpose - with a single item the combo would arm every
 * save on Save, even ones the player never touched. Any value the file holds
 * that is not in this table is added as a raw number so nothing is lost. */
static const BikeName kWeapons[] = {
    {0, "No"},
    {2, "Yes"},
};

static const BikeName kChars[] = {
    {1, "Axle"},
    {2, "Bose Jefferson"},
    {3, "Cydney Bass"},
    {4, "Milwaukee Jon"},
    {5, "Pearl McKurdy"},
    {6, "Rhonda the Rash"},
    {7, "Slim Jim"},
    {8, "Teflon Mike"},
};

static HWND   g_main, g_open, g_save, g_revert, g_name, g_cash, g_bike, g_char,
              g_level, g_weapon, g_new, g_backup, g_max;
static HWND    g_tip;              /* tooltip behind the weapon "i" icon */
static TOOLINFOW g_ti;
static RECT    g_info_rc;          /* where that icon is drawn */
static HFONT  g_font, g_fontBold, g_fontSmall, g_fontTitle, g_fontSub;
static HBRUSH g_brEdit, g_brBg;
static HICON  g_icon;
static int    g_dpi = 96;
static int    g_hoverOpen, g_hoverSave, g_hoverRevert;
static int    g_backup_checked = 0;
static int    g_bike_last = -1;   /* last real bike selection */
static uint8_t g_template[SAVE_SIZE];
static int     g_have_template = 0;
static int     g_race_bits = 0;

/* ---- soundtrack: any *.mp3 in songs\ or music\ next to the exe ---- */
#define MAX_SONGS 32
#define SONG_TIMER 1
static wchar_t g_songs[MAX_SONGS][MAX_PATH];
static wchar_t g_song_label[MAX_SONGS][64];
static int     g_song_count = 0;
static int     g_track = -1;
static int     g_music_open = 0;
static int     g_muted = 0;    /* races won this level, bit 0 = The City */

static GpImage  *g_banner, *g_logo;
static UINT      g_bannerW, g_bannerH, g_logoW, g_logoH;
static ULONG_PTR g_gdiplus;

static wchar_t g_path[MAX_PATH];
static uint8_t g_orig[SAVE_SIZE];
static uint8_t g_work[SAVE_SIZE];
static int     g_loaded = 0;
static int     g_busy = 0;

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

static void fill_rect(HDC dc, RECT r, COLORREF c) {
    HBRUSH br = CreateSolidBrush(c);
    FillRect(dc, &r, br);
    DeleteObject(br);
}

/* vertical black gradient, keeps white text readable without a hard seam */
static void scrim_gradient(HDC dc, RECT r, int topAlpha, int bottomAlpha) {
    const int N = 64;
    BITMAPINFO bi = {0};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = 1;
    bi.bmiHeader.biHeight = -N;   /* top-down */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bmp) { DeleteDC(mem); return; }
    HGDIOBJ ob = SelectObject(mem, bmp);
    DWORD *px = (DWORD *)bits;
    for (int i = 0; i < N; i++) {
        int a = topAlpha + (bottomAlpha - topAlpha) * i / (N - 1);
        px[i] = ((DWORD)a) << 24;
    }
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    AlphaBlend(dc, r.left, r.top, r.right - r.left, r.bottom - r.top,
               mem, 0, 0, 1, N, bf);
    SelectObject(mem, ob);
    DeleteObject(bmp);
    DeleteDC(mem);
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

/* --------------------------------------------------------------- banner */
static void png_res_load(HINSTANCE inst, const wchar_t *name,
                        GpImage **out, UINT *pw, UINT *ph) {
    HRSRC res = FindResourceW(inst, name, RT_RCDATA);
    if (!res) return;
    HGLOBAL hg = LoadResource(inst, res);
    if (!hg) return;
    const void *data = LockResource(hg);
    DWORD size = SizeofResource(inst, res);
    if (!data || !size) return;

    IStream *st = NULL;
    if (FAILED(CreateStreamOnHGlobal(NULL, TRUE, &st)) || !st) return;
    st->lpVtbl->Write(st, data, size, NULL);
    LARGE_INTEGER zero;
    zero.QuadPart = 0;
    st->lpVtbl->Seek(st, zero, STREAM_SEEK_SET, NULL);

    GpBitmap *bmp = NULL;
    if (GdipCreateBitmapFromStream(st, &bmp) == 0 && bmp) {
        *out = (GpImage *)bmp;
        GdipGetImageWidth(*out, pw);
        GdipGetImageHeight(*out, ph);
    }
    st->lpVtbl->Release(st);
}

static void logo_draw(HDC dc, RECT dst) {
    if (!g_logo) return;
    GpGraphics *g = NULL;
    if (GdipCreateFromHDC(dc, &g) != 0 || !g) return;
    GdipSetInterpolationMode(g, 7 /* HighQualityBicubic */);
    GdipSetPixelOffsetMode(g, 2 /* Half */);
    GdipDrawImageRectI(g, g_logo, dst.left, dst.top,
                       dst.right - dst.left, dst.bottom - dst.top);
    GdipDeleteGraphics(g);
}

/* cover-crop: fill the band without stretching, keep the face in frame */
static void banner_draw(HDC dc, RECT dst) {
    int dw = dst.right - dst.left, dh = dst.bottom - dst.top;
    if (g_banner && g_bannerW && g_bannerH) {
        double sx = (double)dw / g_bannerW, sy = (double)dh / g_bannerH;
        double scale = sx > sy ? sx : sy;
        int useW = (int)(dw / scale), useH = (int)(dh / scale);
        if (useW > (int)g_bannerW) useW = g_bannerW;
        if (useH > (int)g_bannerH) useH = g_bannerH;
        int srcX = (int)(((int)g_bannerW - useW) * 0.15); /* bias the crop so the face clears the title */
        int srcY = (int)(((int)g_bannerH - useH) * 0.35);
        GpGraphics *g = NULL;
        if (GdipCreateFromHDC(dc, &g) == 0 && g) {
            GdipSetInterpolationMode(g, 7 /* HighQualityBicubic */);
            GdipSetPixelOffsetMode(g, 2 /* Half */);
            GdipDrawImageRectRectI(g, g_banner, dst.left, dst.top, dw, dh,
                                   srcX, srcY, useW, useH, 2 /* UnitPixel */,
                                   NULL, NULL, NULL);
            GdipDeleteGraphics(g);
            return;
        }
    }
    fill_rect(dc, dst, C_DARK);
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

    g_work[OFF_RACES] = (uint8_t)(g_race_bits & 0x1F);

    int wsel = (int)SendMessageW(g_weapon, CB_GETCURSEL, 0, 0);
    if (wsel >= 0) {
        LRESULT id = SendMessageW(g_weapon, CB_GETITEMDATA, wsel, 0);
        if (id >= 0 && id <= 255) g_work[OFF_WEAPON] = (uint8_t)id;
    }

    int lsel = (int)SendMessageW(g_level, CB_GETCURSEL, 0, 0);
    if (lsel >= 0) {
        LRESULT id = SendMessageW(g_level, CB_GETITEMDATA, lsel, 0);
        if (id >= 0 && id <= 4) {
            g_work[OFF_LEVEL] = (uint8_t)id;
            /* the game clears the race mask when it promotes you (proven by
             * the level-2 save: 0x0B went 0b01111 -> 0 with 0x0A 0 -> 1), so
             * moving the level clears it here too instead of leaving a level
             * marked with the previous level's races */
            if ((uint8_t)id != g_orig[OFF_LEVEL]) g_race_bits = 0;
        }
    }

    int csel = (int)SendMessageW(g_char, CB_GETCURSEL, 0, 0);
    if (csel >= 0) {
        LRESULT id = SendMessageW(g_char, CB_GETITEMDATA, csel, 0);
        if (id >= 1 && id <= 8) g_work[OFF_CHAR] = (uint8_t)id;
    }

    int sel = (int)SendMessageW(g_bike, CB_GETCURSEL, 0, 0);
    if (sel >= 0) {
        LRESULT id = SendMessageW(g_bike, CB_GETITEMDATA, sel, 0);
        if (id >= 0 && id <= 255) g_work[OFF_BIKE] = (uint8_t)id;
    }
}

/* ------------------------------------------------------------- controls */
static HWND make_button(HWND parent, int id, const wchar_t *text) {
    return CreateWindowExW(0, L"BUTTON", text,
                           WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                           0, 0, 10, 10, parent, (HMENU)(INT_PTR)id,
                           GetModuleHandleW(NULL), NULL);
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
        MultiByteToWideChar(CP_ACP, 0, name, -1, text, 96);
    } else {
        swprintf(text, 96, L"Unknown bike");
    }
    int idx = (int)SendMessageW(g_bike, CB_ADDSTRING, 0, (LPARAM)text);
    SendMessageW(g_bike, CB_SETITEMDATA, idx, (LPARAM)id);
}

static void add_bike_sep(const char *label) {
    wchar_t text[64];
    MultiByteToWideChar(CP_ACP, 0, label, -1, text, 64);
    int idx = (int)SendMessageW(g_bike, CB_ADDSTRING, 0, (LPARAM)text);
    SendMessageW(g_bike, CB_SETITEMDATA, idx, (LPARAM)BIKE_SEP);
}

static void fill_form_from_work(void) {
    wchar_t name[64], cash[32];
    g_busy = 1;
    name_from_bytes(g_work, name, 64);
    SetWindowTextW(g_name, name);
    swprintf(cash, 32, L"%lu", (unsigned long)rrs_read32(g_work, OFF_CASH));
    SetWindowTextW(g_cash, cash);

    g_race_bits = g_work[OFF_RACES] & 0x1F;
    SendMessageW(g_weapon, CB_RESETCONTENT, 0, 0);
    {
        int wp = g_work[OFF_WEAPON], have = 0;
        for (size_t i = 0; i < sizeof(kWeapons) / sizeof(kWeapons[0]); i++) {
            wchar_t text[32];
            MultiByteToWideChar(CP_ACP, 0, kWeapons[i].name, -1, text, 32);
            int idx = (int)SendMessageW(g_weapon, CB_ADDSTRING, 0, (LPARAM)text);
            SendMessageW(g_weapon, CB_SETITEMDATA, idx, (LPARAM)kWeapons[i].id);
            if (kWeapons[i].id == wp) have = 1;
        }
        if (!have) {
            wchar_t text[32];
            swprintf(text, 32, L"%d", wp);
            int idx = (int)SendMessageW(g_weapon, CB_ADDSTRING, 0, (LPARAM)text);
            SendMessageW(g_weapon, CB_SETITEMDATA, idx, (LPARAM)wp);
        }
        for (int i = 0; i < (int)SendMessageW(g_weapon, CB_GETCOUNT, 0, 0); i++) {
            if ((int)SendMessageW(g_weapon, CB_GETITEMDATA, i, 0) == wp) {
                SendMessageW(g_weapon, CB_SETCURSEL, i, 0);
                break;
            }
        }
    }

    SendMessageW(g_level, CB_RESETCONTENT, 0, 0);
    int lv = g_work[OFF_LEVEL];
    int lv_have = 0;
    for (size_t i = 0; i < sizeof(kLevels) / sizeof(kLevels[0]); i++) {
        wchar_t text[32];
        MultiByteToWideChar(CP_ACP, 0, kLevels[i].name, -1, text, 32);
        int idx = (int)SendMessageW(g_level, CB_ADDSTRING, 0, (LPARAM)text);
        SendMessageW(g_level, CB_SETITEMDATA, idx, (LPARAM)kLevels[i].id);
        if (kLevels[i].id == lv) lv_have = 1;
    }
    for (int i = 0; i < (int)SendMessageW(g_level, CB_GETCOUNT, 0, 0); i++) {
        if ((int)SendMessageW(g_level, CB_GETITEMDATA, i, 0) == (lv_have ? lv : 0))
            SendMessageW(g_level, CB_SETCURSEL, i, 0);
    }

    SendMessageW(g_char, CB_RESETCONTENT, 0, 0);
    int ch = g_work[OFF_CHAR];
    int ch_have = 0;
    for (size_t i = 0; i < sizeof(kChars) / sizeof(kChars[0]); i++) {
        wchar_t text[64];
        MultiByteToWideChar(CP_ACP, 0, kChars[i].name, -1, text, 64);
        int idx = (int)SendMessageW(g_char, CB_ADDSTRING, 0, (LPARAM)text);
        SendMessageW(g_char, CB_SETITEMDATA, idx, (LPARAM)kChars[i].id);
        if (kChars[i].id == ch) ch_have = 1;
    }
    if (!ch_have) {
        int idx = (int)SendMessageW(g_char, CB_ADDSTRING, 0, (LPARAM)L"Unknown character");
        SendMessageW(g_char, CB_SETITEMDATA, idx, (LPARAM)0);
    }
    for (int i = 0; i < (int)SendMessageW(g_char, CB_GETCOUNT, 0, 0); i++) {
        if ((int)SendMessageW(g_char, CB_GETITEMDATA, i, 0) == (ch_have ? ch : 0)) {
            SendMessageW(g_char, CB_SETCURSEL, i, 0);
            break;
        }
    }

    SendMessageW(g_bike, CB_RESETCONTENT, 0, 0);
    int bike = g_work[OFF_BIKE];
    int have = 0;
    for (size_t i = 0; i < sizeof(kBikes) / sizeof(kBikes[0]); i++) {
        for (size_t k = 0; k < sizeof(kBikeSeps) / sizeof(kBikeSeps[0]); k++)
            if (kBikeSeps[k].at == (int)i) add_bike_sep(kBikeSeps[k].label);
        add_bike_item(kBikes[i].id);
        if (kBikes[i].id == bike) have = 1;
    }
    if (!have) add_bike_item(bike);
    g_bike_last = -1;
    for (int i = 0; i < (int)SendMessageW(g_bike, CB_GETCOUNT, 0, 0); i++) {
        if ((int)SendMessageW(g_bike, CB_GETITEMDATA, i, 0) == bike) {
            SendMessageW(g_bike, CB_SETCURSEL, i, 0);
            g_bike_last = i;
            break;
        }
    }
    g_busy = 0;
}

static void set_status_line(wchar_t *out, size_t cap, COLORREF *colour) {
    if (!g_loaded) {
        wcscpy(out, L"Pick a character, level and bike, then New Save - or open an existing save.");
        *colour = C_MUTED;
        return;
    }
    rebuild_work();
    uint32_t computed = rrs_checksum(g_work);
    uint32_t stored = rrs_read32(g_orig, OFF_CKSUM);
    int dirty = memcmp(g_work, g_orig, SAVE_SIZE) != 0;

    if (dirty) {
        swprintf(out, cap, L"Unsaved changes - Save fixes the checksum");
        *colour = C_WARN;
    } else if (computed != stored) {
        swprintf(out, cap, L"Checksum stale 0x%08lX - Save repairs it",
                 (unsigned long)stored);
        *colour = C_WARN;
    } else {
        swprintf(out, cap, L"Checksum verified 0x%08lX", (unsigned long)stored);
        *colour = C_OK;
    }
}

/* ------------------------------------------------------------- painting */
static void draw_checkbox(const DRAWITEMSTRUCT *di) {
    RECT r = di->rcItem;
    int box = S(15);
    int top = r.top + ((r.bottom - r.top) - box) / 2;
    RECT b = {r.left, top, r.left + box, top + box};

    SetBkMode(di->hDC, TRANSPARENT);
    HBRUSH br = CreateSolidBrush(g_backup_checked ? C_ACCENT : RGB(255, 255, 255));
    HPEN pen = CreatePen(PS_SOLID, 1,
                         g_backup_checked ? C_ACCENT : RGB(0xA8, 0xB0, 0xBE));
    HGDIOBJ ob = SelectObject(di->hDC, br), op = SelectObject(di->hDC, pen);
    RoundRect(di->hDC, b.left, b.top, b.right, b.bottom, S(4), S(4));
    SelectObject(di->hDC, ob);
    SelectObject(di->hDC, op);
    DeleteObject(br);
    DeleteObject(pen);

    if (g_backup_checked) {
        HPEN tick = CreatePen(PS_SOLID, S(2), RGB(255, 255, 255));
        HGDIOBJ ot = SelectObject(di->hDC, tick);
        MoveToEx(di->hDC, b.left + S(3), b.top + S(8), NULL);
        LineTo(di->hDC, b.left + S(6), b.top + S(11));
        LineTo(di->hDC, b.left + S(12), b.top + S(4));
        SelectObject(di->hDC, ot);
        DeleteObject(tick);
    }

    SetTextColor(di->hDC, C_TEXT);
    SelectObject(di->hDC, g_font);
    RECT t = {b.right + S(9), r.top, r.right, r.bottom};
    DrawTextW(di->hDC, L"Backup current Gamesave", -1, &t,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

static void draw_bike_combo(const DRAWITEMSTRUCT *di) {
    HDC dc = di->hDC;
    RECT r = di->rcItem;
    int idx = (int)di->itemID;
    wchar_t text[128];

    text[0] = 0;
    /* ODS_COMBOBOXEDIT means "this is the closed field", not a list row: the
     * system sends the *selected* index with the selected flag set, which would
     * otherwise paint the field in the highlight colour. */
    if (idx == -1 || (di->itemState & ODS_COMBOBOXEDIT)) {
        int sel = (int)SendMessageW(g_bike, CB_GETCURSEL, 0, 0);
        if (sel >= 0) SendMessageW(g_bike, CB_GETLBTEXT, sel, (LPARAM)text);
        fill_rect(dc, r, C_CARD);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, C_TEXT);
        SelectObject(dc, g_font);
        RECT t = r;
        t.left += S(3);
        DrawTextW(dc, text, -1, &t,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }

    SendMessageW(g_bike, CB_GETLBTEXT, (WPARAM)idx, (LPARAM)text);

    if ((int)(INT_PTR)di->itemData == BIKE_SEP) {
        /* class header: a muted caption with a rule running to the right */
        fill_rect(dc, r, C_CARD);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, C_MUTED);
        SelectObject(dc, g_fontSmall);
        RECT t = r;
        t.left += S(6);
        DrawTextW(dc, text, -1, &t, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SIZE sz = {0, 0};
        GetTextExtentPoint32W(dc, text, lstrlenW(text), &sz);
        int x1 = t.left + sz.cx + S(7);
        int y = (r.top + r.bottom) / 2;
        if (x1 < r.right - S(6)) {
            HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
            HGDIOBJ op = SelectObject(dc, pen);
            MoveToEx(dc, x1, y, NULL);
            LineTo(dc, r.right - S(6), y);
            SelectObject(dc, op);
            DeleteObject(pen);
        }
        return;
    }

    int selected = (di->itemState & ODS_SELECTED) != 0;
    fill_rect(dc, r, selected ? C_ACCENT : C_CARD);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, selected ? RGB(255, 255, 255) : C_TEXT);
    SelectObject(dc, g_font);
    RECT t = r;
    t.left += S(3);
    DrawTextW(dc, text, -1, &t,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void draw_button(const DRAWITEMSTRUCT *di) {
    if (di->CtlID == ID_BACKUP) { draw_checkbox(di); return; }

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
        border = hover ? RGB(0x6E, 0x79, 0x8C) : RGB(0x4A, 0x54, 0x63);
        fg = RGB(0xF7, 0xF8, 0xFA);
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

/* --------------------------------------------------------------- music */
/* pulls the tracks baked into the exe out to %TEMP% once, because MCI can
 * only open a file, never a resource */
static void music_extract(void) {
    wchar_t dir[MAX_PATH * 2];
    if (!GetTempPathW(MAX_PATH, dir)) return;
    wcscat(dir, L"D0n8-RoadRash-Editor");
    CreateDirectoryW(dir, NULL);

    for (int i = 1; i <= 4 && g_song_count < MAX_SONGS; i++) {
        wchar_t name[16], path[MAX_PATH * 2];
        swprintf(name, 16, L"MUSIC%d", i);
        HRSRC res = FindResourceW(GetModuleHandleW(NULL), name, RT_RCDATA);
        if (!res) continue;
        DWORD sz = SizeofResource(GetModuleHandleW(NULL), res);
        HGLOBAL hg = LoadResource(GetModuleHandleW(NULL), res);
        const void *blob = hg ? LockResource(hg) : NULL;
        if (!blob || !sz) continue;

        if (swprintf(path, MAX_PATH * 2, L"%ls\\track%d.mp3", dir, i) < 0) continue;

        WIN32_FILE_ATTRIBUTE_DATA fad;
        int have = GetFileAttributesExW(path, GetFileExInfoStandard, &fad) &&
                   fad.nFileSizeHigh == 0 && fad.nFileSizeLow == sz;
        if (!have) {
            HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, NULL);
            if (f == INVALID_HANDLE_VALUE) continue;
            DWORD wrote = 0;
            WriteFile(f, blob, sz, &wrote, NULL);
            CloseHandle(f);
            if (wrote != sz) continue;
        }
        wcscpy(g_songs[g_song_count], path);
        swprintf(g_song_label[g_song_count], 64, L"Track %d", i);
        g_song_count++;
    }
}

static void music_scan(void) {
    wchar_t dir[MAX_PATH], pat[MAX_PATH];
    const wchar_t *subs[] = { L"\\songs\\*.mp3", L"\\music\\*.mp3" };
    g_song_count = 0;
    if (!GetModuleFileNameW(NULL, dir, MAX_PATH)) return;
    wchar_t *slash = wcsrchr(dir, L'\\');
    if (slash) *slash = 0;

    for (size_t k = 0; k < sizeof(subs) / sizeof(subs[0]) && g_song_count < MAX_SONGS; k++) {
        if (swprintf(pat, MAX_PATH, L"%ls%ls", dir, subs[k]) < 0) continue;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(pat, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                g_song_count < MAX_SONGS) {
                if (swprintf(g_songs[g_song_count], MAX_PATH, L"%ls\\%ls",
                             dir, fd.cFileName) > 0) {
                    wcsncpy(g_song_label[g_song_count], fd.cFileName, 63);
                    wchar_t *dot = wcsrchr(g_song_label[g_song_count], L'.');
                    if (dot && dot != g_song_label[g_song_count]) *dot = 0;
                    g_song_count++;
                }
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (g_song_count == 0) music_extract();
}

static DWORD mci(const wchar_t *cmd) {
    return mciSendStringW(cmd, NULL, 0, NULL);
}

static void music_play(int i) {
    wchar_t cmd[MAX_PATH + 128], st[64];
    mci(L"close rrse");
    g_music_open = 0;
    g_track = -1;
    if (i < 0 || i >= g_song_count) return;
    if (swprintf(cmd, MAX_PATH + 128, L"open \"%ls\" type mpegvideo alias rrse",
                 g_songs[i]) < 0) return;
    if (mci(cmd) != 0) {
        if (swprintf(cmd, MAX_PATH + 128, L"open \"%ls\" alias rrse", g_songs[i]) < 0)
            return;
        if (mci(cmd) != 0) return;
    }
    g_music_open = 1;
    g_track = i;
    mci(L"setaudio rrse volume to 550");
    if (g_muted) {
        mci(L"play rrse");
        mci(L"pause rrse");
    } else {
        mci(L"play rrse");
    }
    (void)st;
}

static void music_next(void) {
    if (g_song_count <= 1) {
        if (g_song_count == 1) music_play(0);
        return;
    }
    int i = g_track;
    while (i == g_track) i = rand() % g_song_count;   /* shuffle */
    music_play(i);
}

static void music_toggle_mute(void) {
    g_muted = !g_muted;
    if (!g_music_open) return;
    if (g_muted) mci(L"pause rrse");
    else         mci(L"resume rrse");
}

/* the two buttons, top right of the banner */
static void music_buttons(int w, RECT *mute, RECT *next) {
    int pad = S(24), size = S(34);
    next->right = w - pad;
    next->left = next->right - size;
    next->top = S(14);
    next->bottom = next->top + size;
    mute->right = next->left - S(8);
    mute->left = mute->right - size;
    mute->top = next->top;
    mute->bottom = next->bottom;
}

static void draw_speaker(HDC dc, RECT r, int muted) {
    int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
    POINT body[4] = { {cx - 6, cy - 3}, {cx - 2, cy - 3}, {cx + 2, cy - 7}, {cx + 2, cy + 7} };
    POINT body2[3] = { {cx - 2, cy - 3}, {cx + 2, cy - 7}, {cx + 2, cy + 7} };
    HPEN pen = CreatePen(PS_SOLID, S(2), muted ? RGB(0x8C, 0x93, 0x9F) : RGB(255, 255, 255));
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, cx - 6, cy - 3, cx - 2, cy + 3);
    Polygon(dc, body2, 3);
    (void)body;
    if (muted) {
        MoveToEx(dc, cx + 5, cy - 5, NULL);
        LineTo(dc, cx + 11, cy + 5);
        MoveToEx(dc, cx + 11, cy - 5, NULL);
        LineTo(dc, cx + 5, cy + 5);
    } else {
        Arc(dc, cx + 2, cy - 6, cx + 10, cy + 6, cx + 4, cy + 4, cx + 4, cy - 4);
    }
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
}

static void draw_next_icon(HDC dc, RECT r) {
    int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
    HPEN pen = CreatePen(PS_SOLID, S(2), RGB(255, 255, 255));
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    POINT a[3] = { {cx - 7, cy - 5}, {cx - 1, cy}, {cx - 7, cy + 5} };
    POINT b[3] = { {cx + 1, cy - 5}, {cx + 7, cy}, {cx + 1, cy + 5} };
    Polygon(dc, a, 3);
    Polygon(dc, b, 3);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
}

static void draw_music_button(HDC dc, RECT r, int which) {
    HBRUSH br = CreateSolidBrush(RGB(0x16, 0x1A, 0x22));
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(0x3A, 0x40, 0x4C));
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, S(8), S(8));
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    DeleteObject(pen);
    if (which == 0) draw_speaker(dc, r, g_muted);
    else            draw_next_icon(dc, r);
}

/* the five race boxes, in client coordinates - one source for paint and click */
static void races_boxes(int w, RECT *boxes) {
    int pad = S(24), banner = S(BANNER_H_DESIGN);
    int x = pad + S(18);
    int y2 = banner + S(18) + S(96);
    int rx = x + S(300) + S(12) + S(130) + S(30);
    int ry = y2 + S(6);
    for (int i = 0; i < 5; i++) {
        int bx = rx + i * S(22);
        boxes[i].left = bx;
        boxes[i].top = ry;
        boxes[i].right = bx + S(14);
        boxes[i].bottom = ry + S(14);
    }
    (void)w;
}

/* rect of the small "i" icon drawn after the Weapon label */
static RECT info_rect(void) {
    RECT rc;
    GetClientRect(g_main, &rc);
    int pad = S(24), banner = S(BANNER_H_DESIGN);
    int cardTop = banner + S(18);
    int x = pad + S(18), y2 = cardTop + S(96);
    int lx = x + S(312);
    int tw = S(46);
    HDC dc = GetDC(g_main);
    if (dc) {
        HGDIOBJ old = SelectObject(dc, g_fontSmall);
        SIZE sz;
        sz.cx = 0; sz.cy = 0;
        if (GetTextExtentPoint32W(dc, L"Weapon", 6, &sz) && sz.cx > 0) tw = sz.cx;
        SelectObject(dc, old);
        ReleaseDC(g_main, dc);
    }
    int d = S(14);
    RECT r = { lx + tw + S(7), y2 - S(19) + S(1),
               lx + tw + S(7) + d, y2 - S(19) + S(1) + d };
    return r;
}

static void layout(void) {
    RECT rc;
    GetClientRect(g_main, &rc);
    int w = rc.right, h = rc.bottom;
    int pad = S(24), banner = S(BANNER_H_DESIGN);
    int cardTop = banner + S(18);
    int inner = w - pad * 2 - S(36);

    MoveWindow(g_open, w - pad - S(172), banner - S(34) - S(40), S(172), S(40), TRUE);
    MoveWindow(g_new, w - pad - S(172) - S(12) - S(124), banner - S(34) - S(40),
               S(124), S(40), TRUE);

    int x = pad + S(18), y = cardTop + S(38);
    int chW = S(190);
    int lvW = S(110);
    int cashW = S(150);
    int maxW = S(44);
    int nameW = inner - chW - lvW - cashW - maxW - S(48);
    if (nameW < S(150)) nameW = S(150);
    int y2 = cardTop + S(96);

    MoveWindow(g_char, x, y, chW, S(200), TRUE);
    int lx = x + chW + S(12);
    MoveWindow(g_level, lx, y, lvW, S(180), TRUE);
    int nx = lx + lvW + S(12);
    MoveWindow(g_name, nx, y, nameW, S(24), TRUE);
    int cx = nx + nameW + S(12);
    MoveWindow(g_cash, cx, y, cashW, S(24), TRUE);
    MoveWindow(g_max,  cx + cashW + S(12), y + S(1), maxW, S(22), TRUE);
    MoveWindow(g_bike, x, y2, S(300), S(340), TRUE);
    MoveWindow(g_weapon, x + S(300) + S(12), y2, S(130), S(160), TRUE);

    int by = h - S(24) - S(40);
    int revertX = w - pad - S(150) - S(12) - S(110);
    int backupW = S(200);
    MoveWindow(g_save, w - pad - S(150), by, S(150), S(40), TRUE);
    MoveWindow(g_revert, revertX, by, S(110), S(40), TRUE);
    MoveWindow(g_backup, revertX - S(20) - backupW, by + S(10), backupW, S(22), TRUE);

    /* the tooltip has to follow the icon when the window is resized */
    g_info_rc = info_rect();
    if (g_tip) {
        TOOLINFOW ti;
        memset(&ti, 0, sizeof(ti));
        ti.cbSize = sizeof(ti);
        ti.hwnd   = g_main;
        ti.uId    = 1;
        ti.rect   = g_info_rc;
        SendMessageW(g_tip, TTM_NEWTOOLRECTW, 0, (LPARAM)&ti);
    }
}

static void draw_text_shadow(HDC dc, const wchar_t *text, RECT r, HFONT f,
                             COLORREF c, UINT flags) {
    RECT s = r;
    OffsetRect(&s, S(1), S(1));
    SelectObject(dc, f);
    SetTextColor(dc, RGB(0, 0, 0));
    DrawTextW(dc, text, -1, &s, flags);
    SetTextColor(dc, c);
    DrawTextW(dc, text, -1, &r, flags);
}

static void paint(HDC dc0, const RECT *update) {
    RECT rc;
    GetClientRect(g_main, &rc);
    HDC dc = CreateCompatibleDC(dc0);
    HBITMAP bmp = CreateCompatibleBitmap(dc0, rc.right, rc.bottom);
    HGDIOBJ ob = SelectObject(dc, bmp);

    int w = rc.right, h = rc.bottom;
    int pad = S(24), banner = S(BANNER_H_DESIGN);

    fill_rect(dc, rc, C_BG);

    RECT band = {0, 0, w, banner};
    banner_draw(dc, band);
    scrim_gradient(dc, band, 96, 168);

    SetBkMode(dc, TRANSPARENT);

    /* logo, then the title underneath it, top left */
    int logoW = S(176);
    int logoH = (g_logo && g_logoW) ? MulDiv(logoW, (int)g_logoH, (int)g_logoW) : S(110);
    RECT lr = {pad, S(12), pad + logoW, S(12) + logoH};
    logo_draw(dc, lr);

    RECT tr = {pad, lr.bottom + S(2), pad + S(380), lr.bottom + S(28)};
    draw_text_shadow(dc, L"Game save Editor", tr, g_fontTitle,
                     RGB(255, 255, 255), DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    /* the file the button loaded, tucked under the button itself */
    int btnY = banner - S(34) - S(40);
    if (g_song_count > 0) {
        RECT bm, bn;
        music_buttons(w, &bm, &bn);
        draw_music_button(dc, bm, 0);
        draw_music_button(dc, bn, 1);
    }

    RECT sr = {w - pad - S(430), btnY + S(44), w - pad, btnY + S(62)};
    draw_text_shadow(dc, g_loaded ? g_path : L"New save - not written yet",
                     sr, g_fontSub, RGB(0xE4, 0xE8, 0xEF),
                     DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_PATH_ELLIPSIS);

    int cardTop = banner + S(18);
    RECT card = {pad, cardTop, w - pad, cardTop + S(152)};
    round_card(dc, card, C_CARD, C_BORDER);

    SelectObject(dc, g_fontSmall);
    SetTextColor(dc, C_MUTED);
    int x = pad + S(18), y = cardTop + S(38);
    int inner = w - pad * 2 - S(36);
    int chW = S(190);
    int lvW = S(110);
    int cashW = S(150);
    int maxW = S(44);
    int nameW = inner - chW - lvW - cashW - maxW - S(48);
    if (nameW < S(150)) nameW = S(150);
    int y2 = cardTop + S(96);

    RECT l0 = {x, y - S(19), x + chW, y - S(3)};
    DrawTextW(dc, L"Character", -1, &l0, DT_LEFT | DT_SINGLELINE);
    int lx = x + chW + S(12);
    RECT lv_lab = {lx, y - S(19), lx + lvW, y - S(3)};
    DrawTextW(dc, L"Level", -1, &lv_lab, DT_LEFT | DT_SINGLELINE);
    int nx = lx + lvW + S(12);
    RECT l1 = {nx, y - S(19), nx + nameW, y - S(3)};
    DrawTextW(dc, L"Player name", -1, &l1, DT_LEFT | DT_SINGLELINE);
    int cx = nx + nameW + S(12);
    RECT l2 = {cx, y - S(19), cx + cashW + S(50), y - S(3)};
    DrawTextW(dc, L"Cash ($)", -1, &l2, DT_LEFT | DT_SINGLELINE);
    RECT l3 = {x, y2 - S(19), x + S(300), y2 - S(3)};
    DrawTextW(dc, L"Bike", -1, &l3, DT_LEFT | DT_SINGLELINE);
    RECT l4 = {x + S(312), y2 - S(19), x + S(442), y2 - S(3)};
    DrawTextW(dc, L"Weapon", -1, &l4, DT_LEFT | DT_SINGLELINE);

    /* small "i" beside the Weapon label - hovering it explains the field */
    {
        RECT ir = info_rect();
        HBRUSH ib = CreateSolidBrush(C_CARD);
        HPEN   ip = CreatePen(PS_SOLID, 1, C_MUTED);
        HGDIOBJ ob2 = SelectObject(dc, ib);
        HGDIOBJ op2 = SelectObject(dc, ip);
        Ellipse(dc, ir.left, ir.top, ir.right, ir.bottom);
        SelectObject(dc, ob2);
        SelectObject(dc, op2);
        DeleteObject(ib);
        DeleteObject(ip);
        /* the "i" is drawn as two bars, not text: at 14 px the font's
         * ClearType fringing makes the glyph look coloured and smeared */
        int cxm = (ir.left + ir.right) / 2;
        int dia = ir.bottom - ir.top;
        int bw  = S(2); if (bw < 1) bw = 1;
        HBRUSH ib2 = CreateSolidBrush(C_MUTED);
        RECT rd = { cxm - bw / 2, ir.top + dia / 4, cxm - bw / 2 + bw, ir.top + dia / 4 + bw };
        RECT rs = { cxm - bw / 2, ir.top + dia / 2 - S(1), cxm - bw / 2 + bw, ir.bottom - dia / 4 };
        FillRect(dc, &rd, ib2);
        FillRect(dc, &rs, ib2);
        DeleteObject(ib2);
    }

    HPEN penBorder = CreatePen(PS_SOLID, 1, C_BORDER);
    HGDIOBJ opn = SelectObject(dc, penBorder);
    HGDIOBJ obr = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RECT e1 = {nx - S(5), y - S(4), nx + nameW + S(5), y + S(28)};
    RoundRect(dc, e1.left, e1.top, e1.right, e1.bottom, S(6), S(6));
    RECT e2 = {cx - S(5), y - S(4), cx + cashW + S(5), y + S(28)};
    RoundRect(dc, e2.left, e2.top, e2.right, e2.bottom, S(6), S(6));
    SelectObject(dc, obr);
    SelectObject(dc, opn);
    DeleteObject(penBorder);

    wchar_t status[512];
    COLORREF sc;
    set_status_line(status, 512, &sc);
    SelectObject(dc, g_fontSmall);
    HBRUSH dotBr = CreateSolidBrush(sc);
    HGDIOBJ od = SelectObject(dc, dotBr);
    HGDIOBJ odp = SelectObject(dc, GetStockObject(NULL_PEN));
    int dotY = h - S(24) - S(40) + S(20);
    Ellipse(dc, pad, dotY - S(4), pad + S(9), dotY + S(5));
    SelectObject(dc, od);
    SelectObject(dc, odp);
    DeleteObject(dotBr);

    /* races done in the current level: bit i of 0x0B is race i+1 */
    if (1) {
        RECT boxes[5];
        races_boxes(w, boxes);
        SetTextColor(dc, C_MUTED);
        SelectObject(dc, g_fontSmall);
        RECT rl = {boxes[0].left, boxes[0].top - S(22), w - S(24), boxes[0].top - S(4)};
        DrawTextW(dc, L"Races qualified this level - click to toggle", -1, &rl,
                  DT_LEFT | DT_SINGLELINE);
        for (int i = 0; i < 5; i++) {
            RECT b = boxes[i];
            int done = (g_race_bits >> i) & 1;
            HBRUSH br = CreateSolidBrush(done ? C_ACCENT : RGB(255, 255, 255));
            HPEN pn = CreatePen(PS_SOLID, 1, done ? C_ACCENT : RGB(0xC4, 0xCA, 0xD4));
            HGDIOBJ ob2 = SelectObject(dc, br), op2 = SelectObject(dc, pn);
            RoundRect(dc, b.left, b.top, b.right, b.bottom, S(4), S(4));
            SelectObject(dc, ob2);
            SelectObject(dc, op2);
            DeleteObject(br);
            DeleteObject(pn);
            wchar_t num[8];
            swprintf(num, 8, L"%d", i + 1);
            SetTextColor(dc, done ? RGB(255, 255, 255) : C_MUTED);
            DrawTextW(dc, num, -1, &b, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    SetTextColor(dc, sc);
    RECT st = {pad + S(18), dotY - S(13), w - pad - S(560), dotY + S(12)};
    DrawTextW(dc, status, -1, &st, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    BitBlt(dc0, 0, 0, w, h, dc, 0, 0, SRCCOPY);
    SelectObject(dc, ob);
    DeleteObject(bmp);
    DeleteDC(dc);
    (void)update;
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
    InvalidateRect(g_main, NULL, FALSE);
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
    ofn.lpstrTitle = L"Open game save";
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

/* "<stem> boosted.RRS", next to the original */
static void boosted_path(const wchar_t *src, wchar_t *out, size_t cap) {
    const wchar_t *base = wcsrchr(src, L'\\');
    if (!base) base = wcsrchr(src, L'/');
    base = base ? base + 1 : src;
    size_t dirLen = (size_t)(base - src);

    wchar_t stem[MAX_PATH];
    wcsncpy(stem, base, MAX_PATH - 1);
    stem[MAX_PATH - 1] = 0;
    size_t n = wcslen(stem);
    if (n > 4 && _wcsicmp(stem + n - 4, L".RRS") == 0) stem[n - 4] = 0;

    swprintf(out, cap, L"%.*ls%ls boosted.RRS", (int)dirLen, src, stem);
}

/* builds a fresh career from the embedded template plus whatever the form
 * says, then asks where to write it */
static void do_new_save(void) {
    if (!g_have_template) {
        MessageBoxW(g_main, L"No template in this build.", APP_TITLE,
                    MB_ICONERROR | MB_OK);
        return;
    }

    memcpy(g_work, g_template, SAVE_SIZE);
    memcpy(g_orig, g_template, SAVE_SIZE);
    rebuild_work();

    wchar_t name[64] = L"";
    GetWindowTextW(g_name, name, 64);
    if (!name[0]) {
        wcscpy(name, L"Player");
        SetWindowTextW(g_name, name);
        rebuild_work();
    }
    rrs_write32(g_work, OFF_CKSUM, rrs_checksum(g_work));

    /* default file name: the player name, sanitised */
    wchar_t suggest[MAX_PATH];
    int j = 0;
    for (int i = 0; name[i] && j < MAX_PATH - 8; i++) {
        wchar_t c = name[i];
        if (c == L'\\' || c == L'/' || c == L':' || c == L'*' ||
            c == L'?' || c == L'"' || c == L'<' || c == L'>' || c == L'|')
            c = L'_';
        suggest[j++] = c;
    }
    suggest[j] = 0;
    wcscat(suggest, L".RRS");

    wchar_t file[MAX_PATH];
    wcscpy(file, suggest);
    OPENFILENAMEW ofn = {0};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_main;
    ofn.lpstrFilter = L"Road Rash save (*.rrs)\0*.rrs\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"RRS";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    ofn.lpstrTitle = L"Save the new game save";
    if (!GetSaveFileNameW(&ofn)) return;

    if (!write_file(file, g_work)) {
        wchar_t msg[360];
        swprintf(msg, 360, L"Could not write the file (%lu).", GetLastError());
        MessageBoxW(g_main, msg, APP_TITLE, MB_ICONERROR | MB_OK);
        return;
    }

    wcscpy(g_path, file);
    memcpy(g_orig, g_work, SAVE_SIZE);
    g_loaded = 1;
    EnableWindow(g_save, TRUE);
    EnableWindow(g_revert, TRUE);
    InvalidateRect(g_main, NULL, FALSE);

    wchar_t msg[560];
    swprintf(msg, 560, L"New game save written.\n\n%ls\n\n"
                       L"Level %d, %d races done, checksum 0x%08lX.",
             file, (int)g_work[OFF_LEVEL] + 1, (int)g_work[OFF_RACES],
             (unsigned long)rrs_read32(g_work, OFF_CKSUM));
    MessageBoxW(g_main, msg, APP_TITLE, MB_ICONINFORMATION | MB_OK);
}

static void do_save(void) {
    if (!g_loaded) { do_new_save(); return; }
    rebuild_work();
    rrs_write32(g_work, OFF_CKSUM, rrs_checksum(g_work));

    int backup_copy = g_backup_checked;
    wchar_t target[MAX_PATH + 32];
    wchar_t bak[MAX_PATH + 32] = L"";

    if (backup_copy) {
        boosted_path(g_path, target, MAX_PATH + 32);
    } else {
        wcscpy(target, g_path);
        swprintf(bak, MAX_PATH + 32, L"%ls.bak", g_path);
        if (GetFileAttributesW(bak) == INVALID_FILE_ATTRIBUTES)
            CopyFileW(g_path, bak, FALSE);
    }

    if (!write_file(target, g_work)) {
        wchar_t msg[360];
        swprintf(msg, 360, L"Could not write the file (%lu).\n\n"
                           L"If the game or Steam is running, close it and try again.",
                 GetLastError());
        MessageBoxW(g_main, msg, APP_TITLE, MB_ICONERROR | MB_OK);
        return;
    }

    wcscpy(g_path, target);
    memcpy(g_orig, g_work, SAVE_SIZE);
    InvalidateRect(g_main, NULL, FALSE);

    wchar_t msg[560];
    if (backup_copy) {
        swprintf(msg, 560, L"Saved as a new file - your original is untouched.\n\n"
                           L"%ls\n\nChecksum 0x%08lX - the game will load it.",
                 target, (unsigned long)rrs_read32(g_work, OFF_CKSUM));
    } else {
        swprintf(msg, 560, L"Saved.\n\nChecksum 0x%08lX - the game will load this file.\n"
                           L"Original copy kept as:\n%ls",
                 (unsigned long)rrs_read32(g_work, OFF_CKSUM), bak);
    }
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
        if (*flag == 0) { *flag = 1; InvalidateRect(h, NULL, FALSE); }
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
    case ID_NEW:    if (code == BN_CLICKED) do_new_save(); break;
    case ID_SAVE:   if (code == BN_CLICKED) do_save(); break;
    case ID_REVERT:
        if (code == BN_CLICKED && g_loaded) {
            memcpy(g_work, g_orig, SAVE_SIZE);
            fill_form_from_work();
            InvalidateRect(g_main, NULL, FALSE);
        }
        break;
    case ID_BACKUP:
        if (code == BN_CLICKED) {
            g_backup_checked = !g_backup_checked;
            InvalidateRect(g_backup, NULL, FALSE);
        }
        break;
    case ID_MAXCASH:
        if (code == BN_CLICKED) SetWindowTextW(g_cash, L"4294967295");
        break;
    case ID_NAME:
    case ID_CASH:
        if (code == EN_CHANGE && !g_busy && g_loaded)
            InvalidateRect(g_main, NULL, FALSE);
        break;
    case ID_BIKE:
        if (code == CBN_SELCHANGE && !g_busy) {
            int sel = (int)SendMessageW(g_bike, CB_GETCURSEL, 0, 0);
            if (sel >= 0 &&
                (int)(INT_PTR)SendMessageW(g_bike, CB_GETITEMDATA, sel, 0) == BIKE_SEP) {
                /* a class header is not a bike: snap back to the real pick */
                if (g_bike_last >= 0)
                    SendMessageW(g_bike, CB_SETCURSEL, g_bike_last, 0);
                else
                    fill_form_from_work();
                break;
            }
            g_bike_last = sel;
            if (g_loaded) InvalidateRect(g_main, NULL, FALSE);
        }
        break;
    case ID_WEAPON:
    case ID_LEVEL:
    case ID_CHAR:
        if (code == CBN_SELCHANGE && !g_busy && g_loaded)
            InvalidateRect(g_main, NULL, FALSE);
        break;
    }
}

static LRESULT CALLBACK wnd_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_CREATE: {
        g_dpi = dpi_of(h);
        g_font      = make_font(10, 0, L"Segoe UI");
        g_fontBold  = make_font(10, 1, L"Segoe UI");
        g_fontSmall = make_font(8, 0, L"Segoe UI");
        g_fontSub   = make_font(9, 0, L"Segoe UI");
        g_fontTitle = make_font(19, 1, L"Segoe UI");
        g_brEdit = CreateSolidBrush(C_CARD);
        g_brBg = CreateSolidBrush(C_BG);

        png_res_load(GetModuleHandleW(NULL), L"BANNER", &g_banner, &g_bannerW, &g_bannerH);
        png_res_load(GetModuleHandleW(NULL), L"LOGO", &g_logo, &g_logoW, &g_logoH);

        {
            HRSRC tr = FindResourceW(GetModuleHandleW(NULL), L"TEMPLATE", RT_RCDATA);
            if (tr) {
                HGLOBAL th = LoadResource(GetModuleHandleW(NULL), tr);
                const void *tp = th ? LockResource(th) : NULL;
                DWORD tsz = SizeofResource(GetModuleHandleW(NULL), tr);
                if (tp && tsz == SAVE_SIZE) {
                    memcpy(g_template, tp, SAVE_SIZE);
                    g_have_template = 1;
                    memcpy(g_work, g_template, SAVE_SIZE);
                    memcpy(g_orig, g_template, SAVE_SIZE);
                }
            }
        }

        music_scan();
        if (g_song_count > 0) {
            music_play(rand() % g_song_count);
            SetTimer(h, SONG_TIMER, 1000, NULL);
        }

        g_open   = make_button(h, ID_OPEN, L"Open Game Save");
        g_new    = make_button(h, ID_NEW, L"New Save");
        g_save   = make_button(h, ID_SAVE, L"Save");
        g_revert = make_button(h, ID_REVERT, L"Revert");
        g_max    = make_button(h, ID_MAXCASH, L"Max");

        g_name = make_edit(h, ID_NAME, ES_AUTOHSCROLL);
        g_cash = make_edit(h, ID_CASH, ES_NUMBER | ES_AUTOHSCROLL);

        g_backup = CreateWindowExW(0, L"BUTTON", L"Backup current Gamesave",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                   0, 0, 10, 10, h, (HMENU)ID_BACKUP,
                                   GetModuleHandleW(NULL), NULL);

        g_weapon = CreateWindowExW(0, L"COMBOBOX", L"",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                     CBS_DROPDOWNLIST | WS_VSCROLL,
                                 0, 0, 10, 160, h, (HMENU)ID_WEAPON,
                                 GetModuleHandleW(NULL), NULL);

        g_level = CreateWindowExW(0, L"COMBOBOX", L"",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                     CBS_DROPDOWNLIST | WS_VSCROLL,
                                 0, 0, 10, 160, h, (HMENU)ID_LEVEL,
                                 GetModuleHandleW(NULL), NULL);

        g_char = CreateWindowExW(0, L"COMBOBOX", L"",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                     CBS_DROPDOWNLIST | WS_VSCROLL,
                                 0, 0, 10, 200, h, (HMENU)ID_CHAR,
                                 GetModuleHandleW(NULL), NULL);

        g_bike = CreateWindowExW(0, L"COMBOBOX", L"",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                     CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED |
                                     CBS_HASSTRINGS | WS_VSCROLL,
                                 0, 0, 10, 200, h, (HMENU)ID_BIKE,
                                 GetModuleHandleW(NULL), NULL);

        SendMessageW(g_name, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(g_cash, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(g_char, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(g_level, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(g_weapon, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(g_bike, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(g_open, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
        SendMessageW(g_new, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
        SendMessageW(g_save, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
        SendMessageW(g_revert, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
        SendMessageW(g_max, WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
        SendMessageW(g_backup, WM_SETFONT, (WPARAM)g_font, TRUE);
    SendMessageW(g_backup, WM_CHANGEUISTATE,
                 MAKEWPARAM(UIS_CLEAR, UISF_HIDEACCEL | UISF_HIDEFOCUS), 0);

        SendMessageW(g_cash, EM_SETLIMITTEXT, 10, 0);
        SendMessageW(g_name, EM_SETLIMITTEXT, 19, 0);

        /* tooltip behind the "i" beside Weapon */
        g_tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL,
                                WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                                CW_USEDEFAULT, CW_USEDEFAULT,
                                CW_USEDEFAULT, CW_USEDEFAULT,
                                h, NULL, GetModuleHandleW(NULL), NULL);
        if (g_tip) {
            memset(&g_ti, 0, sizeof(g_ti));
            g_ti.cbSize   = sizeof(g_ti);
            g_ti.uFlags   = TTF_SUBCLASS;
            g_ti.hwnd     = h;
            g_ti.hinst    = GetModuleHandleW(NULL);
            g_ti.uId      = 1;
            g_ti.lpszText = (LPWSTR)L"This option is only valid for the first race. "
                                    L"It is reset between races by the game.";
            g_ti.rect     = info_rect();
            SendMessageW(g_tip, TTM_ADDTOOLW, 0, (LPARAM)&g_ti);
            SendMessageW(g_tip, TTM_SETMAXTIPWIDTH, 0, S(300));
            SendMessageW(g_tip, TTM_SETDELAYTIME, TTDT_INITIAL, 300);
        }

        SetWindowSubclass(g_open, btn_proc, 1, (DWORD_PTR)&g_hoverOpen);
        SetWindowSubclass(g_new, btn_proc, 4, (DWORD_PTR)&g_hoverRevert);
        SetWindowSubclass(g_save, btn_proc, 2, (DWORD_PTR)&g_hoverSave);
        SetWindowSubclass(g_revert, btn_proc, 3, (DWORD_PTR)&g_hoverRevert);

        if (g_have_template) fill_form_from_work();
        EnableWindow(g_save, TRUE);      /* Save builds a new file if none is open */
        EnableWindow(g_revert, FALSE);
        DragAcceptFiles(h, TRUE);
        layout();
        return 0;
    }
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) layout();
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = S(780);
        mm->ptMinTrackSize.y = S(524);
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
        if (di->CtlType == ODT_COMBOBOX && di->CtlID == ID_BIKE) {
            draw_bike_combo(di);
            return TRUE;
        }
        break;
    }
    case WM_LBUTTONDOWN: {
        if (g_song_count > 0) {
            POINT mpt = {(short)LOWORD(lp), (short)HIWORD(lp)};
            RECT rc0, bm, bn;
            GetClientRect(h, &rc0);
            music_buttons(rc0.right, &bm, &bn);
            if (PtInRect(&bn, mpt)) {
                music_next();
                InvalidateRect(h, NULL, FALSE);
                return 0;
            }
            if (PtInRect(&bm, mpt)) {
                music_toggle_mute();
                InvalidateRect(h, NULL, FALSE);
                return 0;
            }
        }
        {
            POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
            RECT boxes[5], rc;
            GetClientRect(h, &rc);
            races_boxes(rc.right, boxes);
            for (int i = 0; i < 5; i++) {
                if (PtInRect(&boxes[i], pt)) {
                    g_race_bits ^= (1 << i);
                    rebuild_work();
                    InvalidateRect(h, NULL, FALSE);
                    return 0;
                }
            }
        }
        break;
    }
    case WM_TIMER: {
        if (wp == SONG_TIMER && g_music_open) {
            wchar_t mode[32] = {0};
            mciSendStringW(L"status rrse mode", mode, 32, NULL);
            if (_wcsicmp(mode, L"stopped") == 0) {
                music_next();
                InvalidateRect(h, NULL, FALSE);
            }
        }
        break;
    }
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT *mi = (MEASUREITEMSTRUCT *)lp;
        if (mi->CtlType == ODT_COMBOBOX && mi->CtlID == ID_BIKE) {
            mi->itemHeight = S(23);
            return TRUE;
        }
        break;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetBkColor(dc, C_CARD);
        SetTextColor(dc, C_TEXT);
        return (LRESULT)g_brEdit;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wp;
        SetBkColor(dc, C_BG);
        SetTextColor(dc, C_TEXT);
        return (LRESULT)g_brBg;
    }
    case WM_COMMAND:
        on_command(wp);
        return 0;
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
    (void)prev;
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES};
    InitCommonControlsEx(&icc);

    typedef BOOL (WINAPI *PFNDPI)(HANDLE);
    HMODULE u = GetModuleHandleW(L"user32.dll");
    PFNDPI setCtx = (PFNDPI)(void *)GetProcAddress(u, "SetProcessDpiAwarenessContext");
    if (setCtx) setCtx((HANDLE)-4 /* PER_MONITOR_AWARE_V2 */);
    else SetProcessDPIAware();

    GdiplusStartupInput gsi = {0};
    gsi.GdiplusVersion = 1;
    if (GdiplusStartup(&g_gdiplus, &gsi, NULL) != 0) g_gdiplus = 0;

    g_icon = (HICON)LoadImageW(inst, L"APPICON", IMAGE_ICON, 0, 0,
                               LR_DEFAULTSIZE | LR_SHARED);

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

    g_dpi = dpi_of(NULL);
    int w = MulDiv(880, g_dpi, 96), h = MulDiv(532, g_dpi, 96);
    int scrW = GetSystemMetrics(SM_CXSCREEN), scrH = GetSystemMetrics(SM_CYSCREEN);
    g_main = CreateWindowExW(0, L"RRSE_WINDOW", APP_TITLE, WS_OVERLAPPEDWINDOW,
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
    if (g_banner) GdipDisposeImage(g_banner);
    if (g_logo) GdipDisposeImage(g_logo);
    if (g_gdiplus) GdiplusShutdown(g_gdiplus);
    return (int)msg.wParam;
}
