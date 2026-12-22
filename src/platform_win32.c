#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN

#include "pochy_core.h"

#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define POCHY_TIMER_ID       1
#define POCHY_HOVER_TIMER_ID 2

/* Native Win32 Multi-Pet Manager control IDs */
#define ID_MGR_LIST       101
#define ID_MGR_ADD        102
#define ID_MGR_OPEN       103
#define ID_MGR_CLOSE      104
#define ID_MGR_OPEN_ALL   105
#define ID_MGR_CLOSE_OTH  106
#define ID_MGR_DELETE     107

typedef struct {
    PochyApp app;
    HINSTANCE hinst;
    HWND     hwnd;
    HWND     mgr_hwnd;
    int      pet_id;
    bool     deleted_self;
    HDC      mem_dc;
    HBITMAP  dib;
    HBITMAP  old_bmp;
    uint8_t *dib_bits;
    int      dib_w;
    int      dib_h;
    int      win_x;
    int      win_y;
    int      cur_frame;
    bool     picking_file;
    bool     is_hovered;
    bool     edit_mode;
    bool     prev_ctrl_down;
    bool     prev_c_down;
    bool     prev_o_down;
    bool     prev_x_down;
    bool     resizing;
    int      resize_dir_x;
    int      resize_dir_y;
    POINT    resize_start_pt;
    int      resize_start_size;
    int      live_resize_size;
    int      anchor_left;
    int      anchor_top;
    int      anchor_right;
    int      anchor_bottom;
    DWORD    last_resize_tick;
    PochyPetInfo mgr_pets[64];
    int      mgr_pet_count;
} WinState;

static WinState g_st;

static void win_save_config(WinState *st) {
    if (st->deleted_self) return;
    PochyConfig cfg;
    pochy_config_defaults(&cfg);
    snprintf(cfg.image_path, sizeof(cfg.image_path), "%s", st->app.current_path);
    cfg.win_x = st->win_x;
    cfg.win_y = st->win_y;
    cfg.has_pos = true;
    cfg.target_size = st->app.target_size;
    cfg.bg_mode = st->app.bg_mode;
    cfg.white_threshold = st->app.white_threshold;
    cfg.bg_r = st->app.bg_r;
    cfg.bg_g = st->app.bg_g;
    cfg.bg_b = st->app.bg_b;
    cfg.bg_color_explicit = st->app.bg_color_explicit;
    pochy_config_save_pet(st->pet_id, &cfg);
}

static void win_free_dib(WinState *st) {
    if (st->mem_dc) {
        if (st->old_bmp) {
            SelectObject(st->mem_dc, st->old_bmp);
            st->old_bmp = NULL;
        }
        if (st->dib) {
            DeleteObject(st->dib);
            st->dib = NULL;
        }
        DeleteDC(st->mem_dc);
        st->mem_dc = NULL;
    }
    st->dib_bits = NULL;
    st->dib_w = 0;
    st->dib_h = 0;
}

static bool win_ensure_dib(WinState *st, int w, int h) {
    if (st->dib && st->dib_w == w && st->dib_h == h) return true;
    win_free_dib(st);

    HDC screen_dc = GetDC(NULL);
    st->mem_dc = CreateCompatibleDC(screen_dc);
    ReleaseDC(NULL, screen_dc);
    if (!st->mem_dc) return false;

    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = w;
    bmi.bmiHeader.biHeight      = -h; /* top-down DIB */
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void *bits = NULL;
    st->dib = CreateDIBSection(st->mem_dc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!st->dib || !bits) {
        win_free_dib(st);
        return false;
    }
    st->old_bmp  = (HBITMAP)SelectObject(st->mem_dc, st->dib);
    st->dib_bits = (uint8_t *)bits;
    st->dib_w    = w;
    st->dib_h    = h;
    return true;
}

static void win_blit_raw_bgra(WinState *st, const uint8_t *bgra, int w, int h) {
    if (!st->hwnd || !bgra || w <= 0 || h <= 0) return;
    if (!win_ensure_dib(st, w, h)) return;
    memcpy(st->dib_bits, bgra, (size_t)w * (size_t)h * 4);

    HDC screen_dc = GetDC(NULL);
    POINT pt_src = { 0, 0 };
    POINT pt_dst = { st->win_x, st->win_y };
    SIZE  sz_wnd = { w, h };
    BLENDFUNCTION bf;
    bf.BlendOp             = AC_SRC_OVER;
    bf.BlendFlags          = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat         = AC_SRC_ALPHA;

    UpdateLayeredWindow(st->hwnd, screen_dc, &pt_dst, &sz_wnd,
                        st->mem_dc, &pt_src, 0, &bf, ULW_ALPHA);
    ReleaseDC(NULL, screen_dc);
}

static void win_render_frame(WinState *st) {
    if (!st->hwnd || !st->app.disp_frames || st->app.frame_count <= 0) return;
    int idx = st->cur_frame % st->app.frame_count;
    if (!st->app.disp_frames[idx].bgra) return;

    int w = st->app.disp_w;
    int h = st->app.disp_h;
    if (!win_ensure_dib(st, w, h)) return;

    if (st->edit_mode) {
        pochy_render_edit_overlay(st->app.disp_frames[idx].bgra, st->dib_bits, w, h);
    } else {
        memcpy(st->dib_bits, st->app.disp_frames[idx].bgra, (size_t)w * (size_t)h * 4);
    }

    HDC screen_dc = GetDC(NULL);
    POINT pt_src = { 0, 0 };
    POINT pt_dst = { st->win_x, st->win_y };
    SIZE  sz_wnd = { w, h };
    BLENDFUNCTION bf;
    bf.BlendOp             = AC_SRC_OVER;
    bf.BlendFlags          = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat         = AC_SRC_ALPHA;

    UpdateLayeredWindow(st->hwnd, screen_dc, &pt_dst, &sz_wnd,
                        st->mem_dc, &pt_src, 0, &bf, ULW_ALPHA);
    ReleaseDC(NULL, screen_dc);
}

static void win_schedule_next_frame(WinState *st) {
    KillTimer(st->hwnd, POCHY_TIMER_ID);
    if (!st->edit_mode && st->app.frame_count > 1 && st->app.disp_frames) {
        int idx = st->cur_frame % st->app.frame_count;
        int delay = st->app.disp_frames[idx].delay_ms;
        if (delay < 15) delay = 50;
        SetTimer(st->hwnd, POCHY_TIMER_ID, (UINT)delay, NULL);
    }
}

static void win_detect_resize_edge(int lx, int ly, int w, int h, int *out_dx, int *out_dy) {
    int margin = 18;
    if (w < 80 || h < 80) margin = 12;
    int dx = 0, dy = 0;
    if (lx < margin) dx = -1;
    else if (lx >= w - margin) dx = 1;
    if (ly < margin) dy = -1;
    else if (ly >= h - margin) dy = 1;
    *out_dx = dx;
    *out_dy = dy;
}

static void win_toggle_edit_mode(WinState *st) {
    st->edit_mode = !st->edit_mode;
    win_render_frame(st);
    win_schedule_next_frame(st);
    win_save_config(st);
}

static void win_spawn_pet(int target_pet_id) {
    wchar_t exe_path[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(NULL, exe_path, MAX_PATH * 2);
    if (n == 0) return;

    wchar_t cmd[MAX_PATH * 2 + 64];
    swprintf(cmd, MAX_PATH * 2 + 64, L"\"%ls\" --pet %d", exe_path, target_pet_id);

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));
    si.cb = sizeof(si);
    if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

static void win_mgr_refresh(WinState *st) {
    if (!st->mgr_hwnd) return;
    HWND lb = GetDlgItem(st->mgr_hwnd, ID_MGR_LIST);
    if (!lb) return;
    SendMessageW(lb, LB_RESETCONTENT, 0, 0);

    st->mgr_pet_count = pochy_pets_list(st->mgr_pets, 64);
    for (int i = 0; i < st->mgr_pet_count; i++) {
        const PochyPetInfo *p = &st->mgr_pets[i];
        wchar_t wname[160];
        MultiByteToWideChar(CP_UTF8, 0, p->display_name, -1, wname, 160);
        wchar_t row[256];
        swprintf(row, 256, L"#%d   [%ls]   %ls   (%d px)",
                 p->id,
                 p->is_running ? L"Abierto" : L"Cerrado",
                 wname,
                 p->target_size);
        SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)row);
    }
}

static LRESULT CALLBACK pochy_mgr_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    WinState *st = &g_st;
    switch (msg) {
        case WM_CREATE: {
            HFONT hfont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
            HWND lb = CreateWindowExW(
                WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_EXTENDEDSEL | LBS_NOTIFY,
                12, 12, 410, 210, hwnd, (HMENU)ID_MGR_LIST, st->hinst, NULL
            );
            SendMessageW(lb, WM_SETFONT, (WPARAM)hfont, TRUE);

            const struct { int id; const wchar_t *txt; int x; int y; int w; } btns[] = {
                { ID_MGR_ADD,       L"+ A\u00F1adir nuevo", 12,  232, 130 },
                { ID_MGR_OPEN,      L"Abrir",               152, 232, 130 },
                { ID_MGR_CLOSE,     L"Cerrar",              292, 232, 130 },
                { ID_MGR_OPEN_ALL,  L"Abrir todos",         12,  268, 130 },
                { ID_MGR_CLOSE_OTH, L"Cerrar otros",        152, 268, 130 },
                { ID_MGR_DELETE,    L"Eliminar",            292, 268, 130 },
            };
            for (int i = 0; i < 6; i++) {
                HWND b = CreateWindowExW(
                    0, L"BUTTON", btns[i].txt,
                    WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                    btns[i].x, btns[i].y, btns[i].w, 28,
                    hwnd, (HMENU)(INT_PTR)btns[i].id, st->hinst, NULL
                );
                SendMessageW(b, WM_SETFONT, (WPARAM)hfont, TRUE);
            }
            st->mgr_hwnd = hwnd;
            win_mgr_refresh(st);
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            HWND lb = GetDlgItem(hwnd, ID_MGR_LIST);

            if (id == ID_MGR_LIST && code == LBN_DBLCLK) {
                id = ID_MGR_OPEN;
            }

            if (id == ID_MGR_ADD) {
                int new_id = pochy_pets_create_new();
                win_spawn_pet(new_id);
                Sleep(150);
                win_mgr_refresh(st);
            } else if (id == ID_MGR_OPEN || id == ID_MGR_CLOSE || id == ID_MGR_DELETE) {
                int sel[64];
                int nsel = (int)SendMessageW(lb, LB_GETSELITEMS, 64, (LPARAM)sel);
                bool close_self = false;
                for (int i = 0; i < nsel; i++) {
                    int idx = sel[i];
                    if (idx < 0 || idx >= st->mgr_pet_count) continue;
                    PochyPetInfo *p = &st->mgr_pets[idx];
                    if (id == ID_MGR_OPEN) {
                        if (!p->is_running) win_spawn_pet(p->id);
                    } else if (id == ID_MGR_CLOSE) {
                        if (p->is_running) {
                            if (p->id == st->pet_id) close_self = true;
                            else if (p->win_handle) PostMessageW((HWND)p->win_handle, WM_CLOSE, 0, 0);
                        }
                    } else if (id == ID_MGR_DELETE) {
                        if (p->id == st->pet_id) {
                            st->deleted_self = true;
                            close_self = true;
                        } else {
                            if (p->is_running && p->win_handle) {
                                PostMessageW((HWND)p->win_handle, WM_CLOSE, 0, 0);
                                Sleep(100);
                            }
                            pochy_pet_delete_files(p->id);
                        }
                    }
                }
                if (close_self) {
                    DestroyWindow(hwnd);
                    DestroyWindow(st->hwnd);
                    return 0;
                }
                Sleep(120);
                win_mgr_refresh(st);
            } else if (id == ID_MGR_OPEN_ALL) {
                for (int i = 0; i < st->mgr_pet_count; i++) {
                    if (!st->mgr_pets[i].is_running) {
                        win_spawn_pet(st->mgr_pets[i].id);
                    }
                }
                Sleep(150);
                win_mgr_refresh(st);
            } else if (id == ID_MGR_CLOSE_OTH) {
                for (int i = 0; i < st->mgr_pet_count; i++) {
                    if (st->mgr_pets[i].is_running && st->mgr_pets[i].id != st->pet_id &&
                        st->mgr_pets[i].win_handle) {
                        PostMessageW((HWND)st->mgr_pets[i].win_handle, WM_CLOSE, 0, 0);
                    }
                }
                Sleep(120);
                win_mgr_refresh(st);
            }
            return 0;
        }

        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            st->mgr_hwnd = NULL;
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void win_open_pet_manager(WinState *st) {
    win_save_config(st);
    if (st->mgr_hwnd && IsWindow(st->mgr_hwnd)) {
        win_mgr_refresh(st);
        SetForegroundWindow(st->mgr_hwnd);
        return;
    }
    static bool mgr_registered = false;
    if (!mgr_registered) {
        WNDCLASSEXW mc;
        ZeroMemory(&mc, sizeof(mc));
        mc.cbSize        = sizeof(mc);
        mc.lpfnWndProc   = pochy_mgr_proc;
        mc.hInstance     = st->hinst;
        mc.hCursor       = LoadCursorW(NULL, IDC_ARROW);
        mc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        mc.lpszClassName = L"PochyManagerWindowClass";
        RegisterClassExW(&mc);
        mgr_registered = true;
    }

    int mw = 450, mh = 345;
    int mx = st->win_x + 30, my = st->win_y + 30;
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    if (mx + mw > work.right)  mx = work.right - mw - 20;
    if (my + mh > work.bottom) my = work.bottom - mh - 20;
    if (mx < work.left) mx = work.left + 20;
    if (my < work.top)  my = work.top + 20;

    st->mgr_hwnd = CreateWindowExW(
        WS_EX_TOPMOST,
        L"PochyManagerWindowClass",
        L"Pochy \u2014 Gestor de personajes",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        mx, my, mw, mh,
        st->hwnd, NULL, st->hinst, NULL
    );
    if (st->mgr_hwnd) {
        ShowWindow(st->mgr_hwnd, SW_SHOW);
        SetForegroundWindow(st->mgr_hwnd);
    }
}

static void win_open_color_dialog(WinState *st, uint8_t init_r, uint8_t init_g, uint8_t init_b) {
    static COLORREF cust_colors[16] = {
        RGB(255, 255, 255), RGB(0, 0, 0),     RGB(0, 255, 0),     RGB(0, 0, 255),
        RGB(255, 0, 255),   RGB(0, 255, 255), RGB(240, 240, 240), RGB(32, 32, 32),
        RGB(255, 240, 245), RGB(230, 245, 255), RGB(245, 245, 220), RGB(128, 128, 128),
        RGB(255, 0, 0),     RGB(255, 255, 0), RGB(0, 128, 0),     RGB(128, 0, 128)
    };
    cust_colors[0] = RGB(init_r, init_g, init_b);

    CHOOSECOLORW cc;
    ZeroMemory(&cc, sizeof(cc));
    cc.lStructSize  = sizeof(cc);
    cc.hwndOwner    = st->hwnd;
    cc.rgbResult    = RGB(init_r, init_g, init_b);
    cc.lpCustColors = cust_colors;
    cc.Flags        = CC_RGBINIT | CC_FULLOPEN;

    int old_w = st->app.disp_w;
    int old_h = st->app.disp_h;
    if (ChooseColorW(&cc)) {
        uint8_t cr = GetRValue(cc.rgbResult);
        uint8_t cg = GetGValue(cc.rgbResult);
        uint8_t cb = GetBValue(cc.rgbResult);
        pochy_set_bg_color(&st->app, cr, cg, cb, POCHY_BG_SMART, true);
    } else {
        /* Cancel -> keep original image / native transparency untouched */
        pochy_set_bg_color(&st->app, st->app.bg_r, st->app.bg_g, st->app.bg_b, POCHY_BG_OFF, false);
    }
    st->win_x += (old_w - st->app.disp_w) / 2;
    st->win_y += (old_h - st->app.disp_h) / 2;
    win_render_frame(st);
    win_save_config(st);
}

static void win_apply_loaded(WinState *st, int old_w, int old_h, bool ask_bg_color) {
    uint8_t dr = 255, dg = 255, db = 255;
    pochy_detect_border_color(&st->app, &dr, &dg, &db);
    pochy_set_bg_color(&st->app, dr, dg, db,
                       st->app.has_native_alpha ? POCHY_BG_OFF : POCHY_BG_SMART,
                       false);
    st->cur_frame = 0;
    st->win_x += (old_w - st->app.disp_w) / 2;
    st->win_y += (old_h - st->app.disp_h) / 2;
    win_render_frame(st);
    win_schedule_next_frame(st);
    win_save_config(st);

    if (ask_bg_color) {
        win_open_color_dialog(st, dr, dg, db);
    }
}

static void win_open_file_dialog(WinState *st) {
    if (st->picking_file) return;
    st->picking_file = true;

    wchar_t file_buf[MAX_PATH * 4];
    file_buf[0] = L'\0';

    wchar_t init_dir[MAX_PATH * 4];
    init_dir[0] = L'\0';
    if (st->app.current_path[0]) {
        MultiByteToWideChar(CP_UTF8, 0, st->app.current_path, -1, init_dir, MAX_PATH * 4);
        wchar_t *slash = wcsrchr(init_dir, L'\\');
        if (!slash) slash = wcsrchr(init_dir, L'/');
        if (slash) *slash = L'\0';
        else init_dir[0] = L'\0';
    }

    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize     = sizeof(ofn);
    ofn.hwndOwner       = st->hwnd;
    ofn.lpstrFilter     = L"GIFs e im\u00E1genes (*.gif;*.png;*.jpg;*.jpeg;*.bmp;*.tga)\0*.gif;*.png;*.jpg;*.jpeg;*.bmp;*.tga\0Todos los archivos (*.*)\0*.*\0\0";
    ofn.lpstrFile       = file_buf;
    ofn.nMaxFile        = (DWORD)(sizeof(file_buf) / sizeof(file_buf[0]));
    ofn.lpstrInitialDir = init_dir[0] ? init_dir : NULL;
    ofn.lpstrTitle      = L"Pochy \u2014 Selecciona un GIF o imagen";
    ofn.Flags           = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;

    if (GetOpenFileNameW(&ofn)) {
        char utf8_path[1024];
        int n = WideCharToMultiByte(CP_UTF8, 0, file_buf, -1, utf8_path, sizeof(utf8_path), NULL, NULL);
        if (n > 0) {
            int old_w = st->app.disp_w;
            int old_h = st->app.disp_h;
            if (pochy_load_file(&st->app, utf8_path)) {
                win_apply_loaded(st, old_w, old_h, true);
            }
        }
    }

    st->picking_file = false;
}

static LRESULT CALLBACK pochy_wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    WinState *st = &g_st;

    switch (msg) {
        case WM_TIMER:
            if (wParam == POCHY_TIMER_ID && !st->edit_mode && st->app.frame_count > 1) {
                st->cur_frame = (st->cur_frame + 1) % st->app.frame_count;
                win_render_frame(st);
                win_schedule_next_frame(st);
            } else if (wParam == POCHY_HOVER_TIMER_ID) {
                if (st->is_hovered && !st->picking_file && !st->resizing) {
                    bool ctrl_down = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                    bool c_down    = (GetAsyncKeyState('C') & 0x8000) != 0;
                    bool o_down    = (GetAsyncKeyState('O') & 0x8000) != 0;
                    bool x_down    = (GetAsyncKeyState('X') & 0x8000) != 0;

                    if (ctrl_down && !st->prev_ctrl_down) {
                        st->prev_ctrl_down = true;
                        win_toggle_edit_mode(st);
                    } else if (!ctrl_down) {
                        st->prev_ctrl_down = false;
                    }

                    if (c_down && !st->prev_c_down) {
                        st->prev_c_down = true;
                        st->picking_file = true;
                        uint8_t dr = st->app.bg_r, dg = st->app.bg_g, db = st->app.bg_b;
                        if (!st->app.bg_color_explicit) {
                            pochy_detect_border_color(&st->app, &dr, &dg, &db);
                        }
                        win_open_color_dialog(st, dr, dg, db);
                        st->picking_file = false;
                    } else if (!c_down) {
                        st->prev_c_down = false;
                    }

                    if (o_down && !st->prev_o_down) {
                        st->prev_o_down = true;
                        win_open_pet_manager(st);
                    } else if (!o_down) {
                        st->prev_o_down = false;
                    }

                    if (x_down && !st->prev_x_down) {
                        st->prev_x_down = true;
                        win_save_config(st);
                        DestroyWindow(hwnd);
                    } else if (!x_down) {
                        st->prev_x_down = false;
                    }
                }
            }
            return 0;

        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                LPCWSTR cid = IDC_HAND;
                if (st->edit_mode) {
                    int edx = st->resize_dir_x, edy = st->resize_dir_y;
                    if (!st->resizing) {
                        POINT pt;
                        GetCursorPos(&pt);
                        ScreenToClient(hwnd, &pt);
                        win_detect_resize_edge(pt.x, pt.y, st->app.disp_w, st->app.disp_h, &edx, &edy);
                    }
                    if ((edx < 0 && edy < 0) || (edx > 0 && edy > 0)) cid = IDC_SIZENWSE;
                    else if ((edx > 0 && edy < 0) || (edx < 0 && edy > 0)) cid = IDC_SIZENESW;
                    else if (edx != 0) cid = IDC_SIZEWE;
                    else if (edy != 0) cid = IDC_SIZENS;
                }
                SetCursor(LoadCursorW(NULL, cid));
                return TRUE;
            }
            break;

        case WM_MOUSEMOVE: {
            if (st->resizing) {
                POINT pt;
                GetCursorPos(&pt);
                DWORD tnow = GetTickCount();
                int dx = (pt.x - st->resize_start_pt.x) * st->resize_dir_x;
                int dy = (pt.y - st->resize_start_pt.y) * st->resize_dir_y;
                int delta = (st->resize_dir_x && st->resize_dir_y)
                            ? (abs(dx) >= abs(dy) ? dx : dy)
                            : (st->resize_dir_x ? dx : dy);
                int wanted = st->resize_start_size + delta;
                if (wanted < 48) wanted = 48;
                if (wanted > 900) wanted = 900;
                if (abs(wanted - st->live_resize_size) >= 2 && (tnow - st->last_resize_tick) >= 16) {
                    /* Fast single-frame opaque resize: zero lag even on long GIFs */
                    uint8_t *ov = NULL;
                    int nw = 0, nh = 0;
                    if (pochy_render_live_resize(&st->app, st->cur_frame, wanted, &ov, &nw, &nh)) {
                        st->last_resize_tick = tnow;
                        st->live_resize_size = wanted;
                        if (st->resize_dir_x < 0) st->win_x = st->anchor_right - nw;
                        else if (st->resize_dir_x > 0) st->win_x = st->anchor_left;
                        else st->win_x = (st->anchor_left + st->anchor_right - nw) / 2;

                        if (st->resize_dir_y < 0) st->win_y = st->anchor_bottom - nh;
                        else if (st->resize_dir_y > 0) st->win_y = st->anchor_top;
                        else st->win_y = (st->anchor_top + st->anchor_bottom - nh) / 2;

                        win_blit_raw_bgra(st, ov, nw, nh);
                        free(ov);
                    }
                }
            } else if (!st->is_hovered) {
                st->is_hovered = true;
                st->prev_ctrl_down = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                st->prev_c_down    = (GetAsyncKeyState('C') & 0x8000) != 0;
                st->prev_o_down    = (GetAsyncKeyState('O') & 0x8000) != 0;
                st->prev_x_down    = (GetAsyncKeyState('X') & 0x8000) != 0;
                TRACKMOUSEEVENT tme;
                ZeroMemory(&tme, sizeof(tme));
                tme.cbSize    = sizeof(tme);
                tme.dwFlags   = TME_LEAVE;
                tme.hwndTrack = hwnd;
                TrackMouseEvent(&tme);
                SetTimer(hwnd, POCHY_HOVER_TIMER_ID, 35, NULL);
            }
            return 0;
        }

        case WM_MOUSELEAVE:
            st->is_hovered = false;
            st->prev_ctrl_down = false;
            st->prev_c_down = false;
            st->prev_o_down = false;
            st->prev_x_down = false;
            KillTimer(hwnd, POCHY_HOVER_TIMER_ID);
            return 0;

        case WM_LBUTTONDOWN: {
            int lx = (int)(short)LOWORD(lParam);
            int ly = (int)(short)HIWORD(lParam);
            int edx = 0, edy = 0;
            if (st->edit_mode) {
                win_detect_resize_edge(lx, ly, st->app.disp_w, st->app.disp_h, &edx, &edy);
            }
            if (st->edit_mode && (edx != 0 || edy != 0)) {
                /* Dragging border/corner in edit mode -> fast anchored resize */
                st->resizing = true;
                st->resize_dir_x = edx;
                st->resize_dir_y = edy;
                GetCursorPos(&st->resize_start_pt);
                st->resize_start_size = st->app.target_size;
                st->live_resize_size = st->app.target_size;
                st->anchor_left = st->win_x;
                st->anchor_top = st->win_y;
                st->anchor_right = st->win_x + st->app.disp_w;
                st->anchor_bottom = st->win_y + st->app.disp_h;
                st->last_resize_tick = 0;
                SetCapture(hwnd);
            } else {
                ReleaseCapture();
                SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
                RECT rc;
                if (GetWindowRect(hwnd, &rc)) {
                    st->win_x = rc.left;
                    st->win_y = rc.top;
                    win_save_config(st);
                }
            }
            return 0;
        }

        case WM_LBUTTONUP:
            if (st->resizing) {
                POINT pt;
                GetCursorPos(&pt);
                int dx = (pt.x - st->resize_start_pt.x) * st->resize_dir_x;
                int dy = (pt.y - st->resize_start_pt.y) * st->resize_dir_y;
                int delta = (st->resize_dir_x && st->resize_dir_y)
                            ? (abs(dx) >= abs(dy) ? dx : dy)
                            : (st->resize_dir_x ? dx : dy);
                int wanted = st->resize_start_size + delta;
                if (wanted < 48) wanted = 48;
                if (wanted > 900) wanted = 900;
                if (wanted != st->app.target_size) {
                    pochy_set_size(&st->app, wanted);
                    if (st->resize_dir_x < 0) st->win_x = st->anchor_right - st->app.disp_w;
                    else if (st->resize_dir_x > 0) st->win_x = st->anchor_left;
                    else st->win_x = (st->anchor_left + st->anchor_right - st->app.disp_w) / 2;

                    if (st->resize_dir_y < 0) st->win_y = st->anchor_bottom - st->app.disp_h;
                    else if (st->resize_dir_y > 0) st->win_y = st->anchor_top;
                    else st->win_y = (st->anchor_top + st->anchor_bottom - st->app.disp_h) / 2;

                    win_render_frame(st);
                }
                st->resizing = false;
                ReleaseCapture();
                win_save_config(st);
            }
            return 0;

        case WM_CAPTURECHANGED:
            if (st->resizing) {
                st->resizing = false;
                win_save_config(st);
            }
            return 0;

        case WM_MOVE: {
            RECT rc;
            if (GetWindowRect(hwnd, &rc)) {
                st->win_x = rc.left;
                st->win_y = rc.top;
            }
            return 0;
        }

        case WM_RBUTTONUP:
            win_open_file_dialog(st);
            return 0;

        case WM_MBUTTONUP:
            win_save_config(st);
            DestroyWindow(hwnd);
            return 0;

        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            if (delta != 0) {
                int old_w = st->app.disp_w;
                int old_h = st->app.disp_h;
                pochy_adjust_size(&st->app, delta > 0 ? 10 : -10);
                st->win_x += (old_w - st->app.disp_w) / 2;
                st->win_y += (old_h - st->app.disp_h) / 2;
                win_render_frame(st);
                win_save_config(st);
            }
            return 0;
        }

        case WM_KEYDOWN: {
            if (wParam == VK_CONTROL && ((lParam & (1 << 30)) == 0) && !st->resizing && !st->is_hovered) {
                win_toggle_edit_mode(st);
                return 0;
            } else if (wParam == VK_ESCAPE) {
                if (st->edit_mode) {
                    st->edit_mode = false;
                    st->resizing = false;
                    win_render_frame(st);
                    win_schedule_next_frame(st);
                } else {
                    win_save_config(st);
                    DestroyWindow(hwnd);
                }
                return 0;
            } else if (wParam == 'Q' || (wParam == 'X' && st->is_hovered)) {
                win_save_config(st);
                DestroyWindow(hwnd);
                return 0;
            } else if (wParam == 'C' && !st->picking_file && !st->is_hovered) {
                st->picking_file = true;
                uint8_t dr = st->app.bg_r, dg = st->app.bg_g, db = st->app.bg_b;
                if (!st->app.bg_color_explicit) {
                    pochy_detect_border_color(&st->app, &dr, &dg, &db);
                }
                win_open_color_dialog(st, dr, dg, db);
                st->picking_file = false;
                return 0;
            } else if (wParam == 'O' && !st->is_hovered) {
                win_open_pet_manager(st);
                return 0;
            } else if (wParam == 'W') {
                int old_w = st->app.disp_w, old_h = st->app.disp_h;
                pochy_cycle_bg_mode(&st->app);
                st->win_x += (old_w - st->app.disp_w) / 2;
                st->win_y += (old_h - st->app.disp_h) / 2;
                win_render_frame(st);
                win_save_config(st);
                return 0;
            } else if (wParam == VK_OEM_PLUS || wParam == VK_ADD) {
                int old_w = st->app.disp_w, old_h = st->app.disp_h;
                pochy_adjust_threshold(&st->app, 6);
                st->win_x += (old_w - st->app.disp_w) / 2;
                st->win_y += (old_h - st->app.disp_h) / 2;
                win_render_frame(st);
                win_save_config(st);
                return 0;
            } else if (wParam == VK_OEM_MINUS || wParam == VK_SUBTRACT) {
                int old_w = st->app.disp_w, old_h = st->app.disp_h;
                pochy_adjust_threshold(&st->app, -6);
                st->win_x += (old_w - st->app.disp_w) / 2;
                st->win_y += (old_h - st->app.disp_h) / 2;
                win_render_frame(st);
                win_save_config(st);
                return 0;
            } else if (wParam == 'R') {
                int old_w = st->app.disp_w, old_h = st->app.disp_h;
                pochy_set_size(&st->app, 200);
                st->win_x += (old_w - st->app.disp_w) / 2;
                st->win_y += (old_h - st->app.disp_h) / 2;
                win_render_frame(st);
                win_save_config(st);
                return 0;
            }
            break;
        }

        case WM_DROPFILES: {
            HDROP hDrop = (HDROP)wParam;
            wchar_t wpath[MAX_PATH * 4];
            if (DragQueryFileW(hDrop, 0, wpath, MAX_PATH * 4) > 0) {
                char utf8_path[1024];
                int n = WideCharToMultiByte(CP_UTF8, 0, wpath, -1, utf8_path, sizeof(utf8_path), NULL, NULL);
                if (n > 0) {
                    int old_w = st->app.disp_w, old_h = st->app.disp_h;
                    if (pochy_load_file(&st->app, utf8_path)) {
                        st->picking_file = true;
                        win_apply_loaded(st, old_w, old_h, true);
                        st->picking_file = false;
                    }
                }
            }
            DragFinish(hDrop);
            return 0;
        }

        case WM_DESTROY:
            KillTimer(hwnd, POCHY_TIMER_ID);
            KillTimer(hwnd, POCHY_HOVER_TIMER_ID);
            PostQuitMessage(0);
            return 0;

        default:
            break;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)pCmdLine;
    (void)nCmdShow;

    /* Enable crisp DPI scaling */
    SetProcessDPIAware();

    ZeroMemory(&g_st, sizeof(g_st));
    g_st.hinst = hInstance;
    g_st.pet_id = 1;

    char cli_utf8[1024] = "";
    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; i++) {
            if (wcscmp(argv[i], L"--pet") == 0 && i + 1 < argc) {
                int parsed = _wtoi(argv[++i]);
                if (parsed >= 1) g_st.pet_id = parsed;
            } else if (argv[i][0] != L'-' && !cli_utf8[0]) {
                WideCharToMultiByte(CP_UTF8, 0, argv[i], -1, cli_utf8, sizeof(cli_utf8), NULL, NULL);
            }
        }
        LocalFree(argv);
    }

    PochyConfig cfg;
    pochy_config_load_pet(g_st.pet_id, &cfg);

    pochy_init(&g_st.app);
    g_st.app.target_size       = cfg.target_size;
    g_st.app.bg_mode           = cfg.bg_mode;
    g_st.app.white_threshold   = cfg.white_threshold;
    g_st.app.bg_r              = cfg.bg_r;
    g_st.app.bg_g              = cfg.bg_g;
    g_st.app.bg_b              = cfg.bg_b;
    g_st.app.bg_color_explicit = cfg.bg_color_explicit;

    bool loaded = false;
    if (cli_utf8[0]) {
        loaded = pochy_load_file(&g_st.app, cli_utf8);
    }

    if (!loaded && cfg.image_path[0]) {
        loaded = pochy_load_file(&g_st.app, cfg.image_path);
    }
    if (!loaded) {
        pochy_load_builtin_mascot(&g_st.app);
    }

    POINT cursor_pt = { 200, 200 };
    GetCursorPos(&cursor_pt);
    HMONITOR hmon = MonitorFromPoint(cursor_pt, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    RECT work = { 0, 0, 800, 600 };
    if (GetMonitorInfoW(hmon, &mi)) {
        work = mi.rcWork;
    } else {
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    }

    bool pos_valid = false;
    if (cfg.has_pos) {
        POINT saved_center = { cfg.win_x + g_st.app.disp_w / 2, cfg.win_y + g_st.app.disp_h / 2 };
        if (MonitorFromPoint(saved_center, MONITOR_DEFAULTTONULL) != NULL) {
            g_st.win_x = cfg.win_x;
            g_st.win_y = cfg.win_y;
            pos_valid = true;
        }
    }
    if (!pos_valid) {
        g_st.win_x = cursor_pt.x - g_st.app.disp_w / 2;
        g_st.win_y = cursor_pt.y - g_st.app.disp_h / 2;
        if (g_st.win_x < work.left) g_st.win_x = work.left + 20;
        if (g_st.win_y < work.top)  g_st.win_y = work.top + 20;
        if (g_st.win_x + g_st.app.disp_w > work.right)  g_st.win_x = work.right - g_st.app.disp_w - 20;
        if (g_st.win_y + g_st.app.disp_h > work.bottom) g_st.win_y = work.bottom - g_st.app.disp_h - 20;
    }

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = pochy_wnd_proc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursorW(NULL, IDC_HAND);
    wc.lpszClassName = L"PochyPetWindowClass";

    if (!RegisterClassExW(&wc)) {
        pochy_destroy(&g_st.app);
        return 1;
    }

    DWORD ex_style = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_ACCEPTFILES;
    g_st.hwnd = CreateWindowExW(
        ex_style,
        wc.lpszClassName,
        L"Pochy",
        WS_POPUP,
        g_st.win_x, g_st.win_y,
        g_st.app.disp_w, g_st.app.disp_h,
        NULL, NULL, hInstance, NULL
    );

    if (!g_st.hwnd) {
        pochy_destroy(&g_st.app);
        return 1;
    }

    ShowWindow(g_st.hwnd, SW_SHOWNOACTIVATE);
    win_render_frame(&g_st);
    win_schedule_next_frame(&g_st);

    int64_t my_pid = (int64_t)GetCurrentProcessId();
    win_save_config(&g_st);
    pochy_pet_register_running(g_st.pet_id, my_pid, (uintptr_t)g_st.hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_st.deleted_self) {
        pochy_pet_delete_files(g_st.pet_id);
    } else {
        win_save_config(&g_st);
        pochy_pet_unregister_running(g_st.pet_id, my_pid);
    }
    win_free_dib(&g_st);
    pochy_destroy(&g_st.app);
    return (int)msg.wParam;
}
