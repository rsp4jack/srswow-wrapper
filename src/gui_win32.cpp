/*
 * Win32 configuration window for the SRSWOW Wrapper (clap.gui).
 * All controls are created programmatically; no resource file is used.
 *
 * The parameter area is a scrollable panel showing every parameter of the
 * current engine at once: checkbox for on/off, combobox for choices, trackbar
 * for numeric values, and the parameter description as a hover tooltip.
 */
#include "plugin.h"
#include "gui_assets.h"

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>

#include <clap/ext/gui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

extern "C" IMAGE_DOS_HEADER __ImageBase;
namespace srs {

LRESULT CALLBACK gui_window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
LRESULT CALLBACK param_panel_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

#ifdef _WIN64
#define SRS_SET_LONG_PTR(h, idx, val) SetWindowLongPtrW((h), (idx), (LONG_PTR)(val))
#define SRS_GET_LONG_PTR(h, idx) ((LONG_PTR)GetWindowLongPtrW((h), (idx)))
#else
#define SRS_SET_LONG_PTR(h, idx, val) SetWindowLongW((h), (idx), (LONG)(val))
#define SRS_GET_LONG_PTR(h, idx) ((LONG_PTR)GetWindowLongW((h), (idx)))
#endif

struct GuiParam {
   int index = -1;
   ParamKind kind = PARAM_BOOL;
   HWND label = nullptr;
   HWND control = nullptr;
   HWND readout = nullptr;
   std::wstring tip;
   double current = 0.0;
};

struct Gui {
   Plugin *plugin = nullptr;
   HWND hwnd = nullptr;
   HWND panel = nullptr;
   HWND tooltip = nullptr;
   bool floating = false;
   bool updating = false;
   int shown_engine = -1;
   int scroll_y = 0;
   int wheel_remainder = 0;
   bool updating_scrollbar = false;
   float scale = 1.0f;
   int dpi = 96;
   double host_scale = 0.0;
   HFONT font = nullptr;
   bool font_owned = false;
   void *parent_hwnd = nullptr;
   std::vector<GuiParam> params;

   HWND lbl_engine = nullptr;
   HWND cmb_engine = nullptr;
   HWND bmp_engine = nullptr;
   HWND lbl_desc = nullptr;
   HWND grp_params = nullptr;
   HWND grp_config = nullptr;
   HWND lbl_mode = nullptr;
   HWND cmb_mode = nullptr;
   HWND lbl_path = nullptr;
   HWND edt_path = nullptr;
   HWND btn_browse = nullptr;
   HWND lbl_hint = nullptr;
   HWND btn_apply = nullptr;
   HWND lbl_status = nullptr;
   HWND edt_status = nullptr;
   HWND grp_about = nullptr;
   HWND bmp_srs = nullptr;
   HWND lbl_about = nullptr;
   HBITMAP srs_bitmap = nullptr;
   HBITMAP engine_bitmaps[ENGINE_COUNT] = {};
};

namespace {

const wchar_t *const kWindowClass = L"SRSWOWWrapperGuiWindow";
const wchar_t *const kPanelClass = L"SRSWOWWrapperParamPanel";
const wchar_t *const kWindowTitle = L"SRSWOW Wrapper";
const wchar_t *const kAboutText =
    L"SRS DLLs \u00A9 2006 SRS Labs, Inc. FOCUS, TruBass, WOW HD, SRS and the (o) symbols "
    L"are trademarks or registered trademarks of SRS Labs, Inc. This unofficial project is not "
    L"affiliated with, endorsed by, or supported by SRS Labs, DTS, Realtek, or any other rights "
    L"holder.";

enum ControlId {
   IDC_ENGINE_COMBO = 1001,
   IDC_MODE_COMBO = 1002,
   IDC_PATH_EDIT = 1003,
   IDC_BROWSE_BUTTON = 1004,
   IDC_APPLY_BUTTON = 1005,
   IDC_STATUS_EDIT = 1006,
   IDC_ABOUT_TEXT = 1007,
   IDC_ABOUT_LOGO = 1008,
   IDC_ENGINE_LOGO = 1009
};

constexpr int kParamControlIdBase = 2000;
constexpr int kSliderSteps = 1000;
constexpr int kRowHeight = 30;
constexpr int kParamLabelX = 8;
constexpr int kParamLabelWidth = 230;
constexpr int kParamCtrlX = 246;
constexpr int kParamSliderWidth = 222;
constexpr int kParamWideWidth = 398;
constexpr int kParamValueX = 476;
constexpr int kParamValueWidth = 168;

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
#ifndef WM_DPICHANGED_AFTERPARENT
#define WM_DPICHANGED_AFTERPARENT 0x02E3
#endif

enum {
   WM_APP_REFRESH = WM_APP + 1
};

ATOM g_class_atom = 0;
ATOM g_panel_class_atom = 0;

/* Dynamically resolved DPI APIs (Win10 1607+); keeping these dynamic preserves
 * Windows 7 compatibility (no new static imports). */
typedef UINT(WINAPI *GetDpiForWindowFn)(HWND);
typedef BOOL(WINAPI *SystemParametersInfoForDpiFn)(UINT, UINT, PVOID, UINT, UINT);
typedef BOOL(WINAPI *AdjustWindowRectExForDpiFn)(LPRECT, DWORD, BOOL, DWORD, UINT);

struct DpiApi {
   GetDpiForWindowFn get_dpi_for_window = nullptr;
   SystemParametersInfoForDpiFn spi_for_dpi = nullptr;
   AdjustWindowRectExForDpiFn adjust_for_dpi = nullptr;
};

const DpiApi &dpi_api() {
   static const DpiApi api = [] {
      DpiApi a;
      HMODULE user32 = GetModuleHandleW(L"user32.dll");
      if (user32) {
         a.get_dpi_for_window = reinterpret_cast<GetDpiForWindowFn>(
             reinterpret_cast<void *>(GetProcAddress(user32, "GetDpiForWindow")));
         a.spi_for_dpi = reinterpret_cast<SystemParametersInfoForDpiFn>(
             reinterpret_cast<void *>(GetProcAddress(user32, "SystemParametersInfoForDpi")));
         a.adjust_for_dpi = reinterpret_cast<AdjustWindowRectExForDpiFn>(
             reinterpret_cast<void *>(GetProcAddress(user32, "AdjustWindowRectExForDpi")));
      }
      return a;
   }();
   return api;
}

int system_dpi_fallback(HWND hwnd) {
   HDC dc = GetDC(hwnd);
   int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
   if (dc)
      ReleaseDC(hwnd, dc);
   return dpi > 0 ? dpi : 96;
}

int window_dpi(HWND hwnd) {
   const DpiApi &api = dpi_api();
   if (api.get_dpi_for_window) {
      UINT dpi = api.get_dpi_for_window(hwnd ? hwnd : GetDesktopWindow());
      if (dpi > 0)
         return static_cast<int>(dpi);
   }
   return system_dpi_fallback(hwnd);
}

inline int sx_for_scale(int logical, double scale) {
   return static_cast<int>(std::lround(static_cast<double>(logical) * scale));
}

inline int sx(const Gui *g, int logical) {
   const double s = (g && g->scale > 0.0f) ? static_cast<double>(g->scale) : 1.0;
   return sx_for_scale(logical, s);
}

void adjust_window_rect_for_dpi(RECT *rc, DWORD style, BOOL menu, DWORD ex_style, int dpi) {
   const DpiApi &api = dpi_api();
   if (api.adjust_for_dpi &&
       api.adjust_for_dpi(rc, style, menu, ex_style, static_cast<UINT>(dpi > 0 ? dpi : 96)))
      return;
   AdjustWindowRectEx(rc, style, menu, ex_style);
}

void ensure_class() {
   if (!g_class_atom) {
      WNDCLASSEXW wc;
      std::memset(&wc, 0, sizeof(wc));
      wc.cbSize = sizeof(wc);
      wc.style = CS_HREDRAW | CS_VREDRAW;
      wc.lpfnWndProc = &gui_window_proc;
      wc.hInstance = reinterpret_cast<HMODULE>(&__ImageBase);
      wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); /* IDC_ARROW */
      wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
      wc.lpszClassName = kWindowClass;
      wc.lpszMenuName = nullptr;
      g_class_atom = RegisterClassExW(&wc);
      if (!g_class_atom && GetLastError() == ERROR_CLASS_ALREADY_EXISTS)
         g_class_atom = 1;
   }
   if (!g_panel_class_atom) {
      WNDCLASSEXW wc;
      std::memset(&wc, 0, sizeof(wc));
      wc.cbSize = sizeof(wc);
      wc.style = CS_HREDRAW | CS_VREDRAW;
      wc.lpfnWndProc = &param_panel_proc;
      wc.hInstance = reinterpret_cast<HMODULE>(&__ImageBase);
      wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
      wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
      wc.lpszClassName = kPanelClass;
      g_panel_class_atom = RegisterClassExW(&wc);
      if (!g_panel_class_atom && GetLastError() == ERROR_CLASS_ALREADY_EXISTS)
         g_panel_class_atom = 1;
   }
}

void free_gui_font(Gui *g) {
   if (!g)
      return;
   if (g->font && g->font_owned)
      DeleteObject(g->font);
   g->font = nullptr;
   g->font_owned = false;
}

void init_gui_font(Gui *g) {
   if (!g)
      return;
   free_gui_font(g);
   const int dpi = g->dpi > 0 ? g->dpi : 96;
   NONCLIENTMETRICSW ncm;
   std::memset(&ncm, 0, sizeof(ncm));
   ncm.cbSize = sizeof(ncm);
   const DpiApi &api = dpi_api();
   bool have = false;
   if (api.spi_for_dpi)
      have = api.spi_for_dpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0,
                             static_cast<UINT>(dpi)) != FALSE;
   if (!have)
      have = SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0) != FALSE;
   LOGFONTW lf;
   std::memset(&lf, 0, sizeof(lf));
   if (have && ncm.lfMessageFont.lfFaceName[0]) {
      lf = ncm.lfMessageFont;
      if (!api.spi_for_dpi) {
         const int sys_dpi = system_dpi_fallback(nullptr);
         if (sys_dpi > 0 && sys_dpi != dpi && lf.lfHeight != 0) {
            const int scaled = static_cast<int>(
                std::lround(static_cast<double>(lf.lfHeight) * static_cast<double>(dpi) /
                            static_cast<double>(sys_dpi)));
            if (scaled != 0)
               lf.lfHeight = scaled;
         }
      }
   } else {
      lf.lfHeight = -static_cast<LONG>(std::lround(12.0 * static_cast<double>(dpi) / 96.0));
      lf.lfWeight = FW_NORMAL;
      lf.lfCharSet = DEFAULT_CHARSET;
      lstrcpynW(lf.lfFaceName, L"MS Shell Dlg", LF_FACESIZE);
   }
   HFONT created = CreateFontIndirectW(&lf);
   if (created) {
      g->font = created;
      g->font_owned = true;
   } else {
      g->font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
      g->font_owned = false;
   }
}

HWND create_control(Gui *g, HWND parent, const wchar_t *cls, const wchar_t *text, DWORD style,
                    DWORD ex_style, int x, int y, int w, int h, int id) {
   HWND ctl = CreateWindowExW(ex_style, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h,
                              parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                              reinterpret_cast<HMODULE>(&__ImageBase), nullptr);
   if (ctl && g && g->font)
      SendMessageW(ctl, WM_SETFONT, reinterpret_cast<WPARAM>(g->font), TRUE);
   return ctl;
}

HBITMAP bitmap_from_bmp(const unsigned char *data, unsigned int size, double scale) {
   if (!data || size < sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER))
      return nullptr;
   BITMAPFILEHEADER bf;
   std::memcpy(&bf, data, sizeof(bf));
   if (bf.bfType != 0x4d42)
      return nullptr;
   BITMAPINFOHEADER bih;
   std::memcpy(&bih, data + sizeof(BITMAPFILEHEADER), sizeof(bih));
   if (bih.biSize < sizeof(BITMAPINFOHEADER) || bih.biPlanes != 1 || bih.biBitCount != 24 ||
       bih.biCompression != BI_RGB || bih.biWidth <= 0 || bih.biHeight == 0)
      return nullptr;
   const size_t width = static_cast<size_t>(bih.biWidth);
   const size_t height = static_cast<size_t>(bih.biHeight < 0 ? -bih.biHeight : bih.biHeight);
   const size_t stride = (width * 3u + 3u) & ~static_cast<size_t>(3u);
   const size_t bytes = stride * height;
   const size_t offset = static_cast<size_t>(bf.bfOffBits);
   const size_t header_bytes = sizeof(BITMAPFILEHEADER) + bih.biSize;
   if (offset < header_bytes || offset > size || bytes > size - offset)
      return nullptr;
   BITMAPINFO bi;
   std::memset(&bi, 0, sizeof(bi));
   bi.bmiHeader = bih;
   void *bits = nullptr;
   HDC dc = GetDC(nullptr);
   HBITMAP hbm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
   if (!hbm || !bits) {
      if (hbm)
         DeleteObject(hbm);
      if (dc)
         ReleaseDC(nullptr, dc);
      return nullptr;
   }
   std::memcpy(bits, data + offset, bytes);
   if (!dc)
      return hbm;
   if (scale <= 0.0)
      scale = 1.0;
   if (std::fabs(scale - 1.0) < 1e-6) {
      ReleaseDC(nullptr, dc);
      return hbm;
   }
   const int src_w = static_cast<int>(width);
   const int src_h = static_cast<int>(height);
   const int dst_w = std::max(1, sx_for_scale(src_w, scale));
   const int dst_h = std::max(1, sx_for_scale(src_h, scale));
   BITMAPINFO dbi;
   std::memset(&dbi, 0, sizeof(dbi));
   dbi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
   dbi.bmiHeader.biWidth = dst_w;
   dbi.bmiHeader.biHeight = static_cast<LONG>(dst_h);
   dbi.bmiHeader.biPlanes = 1;
   dbi.bmiHeader.biBitCount = 32;
   dbi.bmiHeader.biCompression = BI_RGB;
   void *dst_bits = nullptr;
   HBITMAP dst = CreateDIBSection(dc, &dbi, DIB_RGB_COLORS, &dst_bits, nullptr, 0);
   if (dst && dst_bits) {
      HDC src_dc = CreateCompatibleDC(dc);
      HDC dst_dc = CreateCompatibleDC(dc);
      if (src_dc && dst_dc) {
         HGDIOBJ old_src = SelectObject(src_dc, hbm);
         HGDIOBJ old_dst = SelectObject(dst_dc, dst);
         SetStretchBltMode(dst_dc, HALFTONE);
         SetBrushOrgEx(dst_dc, 0, 0, nullptr);
         StretchBlt(dst_dc, 0, 0, dst_w, dst_h, src_dc, 0, 0, src_w, src_h, SRCCOPY);
         SelectObject(src_dc, old_src);
         SelectObject(dst_dc, old_dst);
      }
      if (src_dc)
         DeleteDC(src_dc);
      if (dst_dc)
         DeleteDC(dst_dc);
   }
   ReleaseDC(nullptr, dc);
   if (!dst || !dst_bits) {
      if (dst)
         DeleteObject(dst);
      return hbm;
   }
   DeleteObject(hbm);
   return dst;
}

void free_gui_bitmaps(Gui *g);

void init_gui_bitmaps(Gui *g) {
   free_gui_bitmaps(g);
   const double scale = g->scale > 0.0f ? static_cast<double>(g->scale) : 1.0;
   g->srs_bitmap = bitmap_from_bmp(assets::kLogoSrs, assets::kLogoSrsSize, scale);
   g->engine_bitmaps[ENGINE_WOWHD] =
       bitmap_from_bmp(assets::kLogoWowHd, assets::kLogoWowHdSize, scale);
   g->engine_bitmaps[ENGINE_HP360] =
       bitmap_from_bmp(assets::kLogoHp360, assets::kLogoHp360Size, scale);
   g->engine_bitmaps[ENGINE_TSHD] =
       bitmap_from_bmp(assets::kLogoTsHd, assets::kLogoTsHdSize, scale);
   g->engine_bitmaps[ENGINE_TSXT] =
       bitmap_from_bmp(assets::kLogoTsXt, assets::kLogoTsXtSize, scale);
}

void free_gui_bitmaps(Gui *g) {
   if (!g)
      return;
   if (g->srs_bitmap) {
      DeleteObject(g->srs_bitmap);
      g->srs_bitmap = nullptr;
   }
   for (int i = 0; i < ENGINE_COUNT; ++i) {
      if (g->engine_bitmaps[i]) {
         DeleteObject(g->engine_bitmaps[i]);
         g->engine_bitmaps[i] = nullptr;
      }
   }
}

void update_engine_logo(Gui *g, int engine) {
   if (!g || !g->bmp_engine)
      return;
   HBITMAP bmp = nullptr;
   if (engine >= 0 && engine < ENGINE_COUNT && engine != ENGINE_WOWXT)
      bmp = g->engine_bitmaps[engine];
   if (!bmp)
      bmp = g->engine_bitmaps[ENGINE_WOWHD];
   if (!bmp)
      return;
   SendMessageW(g->bmp_engine, STM_SETIMAGE, IMAGE_BITMAP, reinterpret_cast<LPARAM>(bmp));
   BITMAP bm;
   if (GetObjectW(bmp, sizeof(bm), &bm)) {
      const int x = sx(g, kGuiWidth) - sx(g, 16) - bm.bmWidth;
      SetWindowPos(g->bmp_engine, nullptr, x, sx(g, 8), bm.bmWidth, bm.bmHeight,
                   SWP_NOZORDER | SWP_NOACTIVATE);
   }
}

void add_tooltip(HWND tooltip, HWND owner, HWND target, const std::wstring &text) {
   if (!tooltip || !target || text.empty())
      return;
   TOOLINFOW ti;
   std::memset(&ti, 0, sizeof(ti));
   /* Native comctl32 v6 rejects the V3 size (sizeof(TOOLINFOW), which includes
    * lpReserved); V2 is accepted by both native Windows and Wine. */
   ti.cbSize = TTTOOLINFOW_V2_SIZE;
   ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
   ti.hwnd = owner;
   ti.uId = reinterpret_cast<UINT_PTR>(target);
   ti.lpszText = const_cast<wchar_t *>(text.c_str());
   SendMessageW(tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
}

void set_readout(GuiParam &row, const ParamDef &pd, double value) {
   if (!row.readout)
      return;
   char buf[160];
   format_param_value(pd, value, buf, sizeof(buf));
   SetWindowTextW(row.readout, utf8_to_wide(buf).c_str());
}

void update_scrollbar(Gui *g) {
   if (!g || !g->panel || g->updating_scrollbar)
      return;
   g->updating_scrollbar = true;
   RECT rc;
   GetClientRect(g->panel, &rc);
   const int client_h = rc.bottom - rc.top;
   const int content_h = static_cast<int>(g->params.size()) * sx(g, kRowHeight) + sx(g, 8);
   const bool need_scrollbar = content_h > client_h;
   const bool has_scrollbar = (GetWindowLongW(g->panel, GWL_STYLE) & WS_VSCROLL) != 0;
   if (need_scrollbar != has_scrollbar) {
      ShowScrollBar(g->panel, SB_VERT, need_scrollbar);
      GetClientRect(g->panel, &rc);
   }
   SCROLLINFO si;
   std::memset(&si, 0, sizeof(si));
   si.cbSize = sizeof(si);
   si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
   si.nMin = 0;
   si.nMax = content_h > 0 ? content_h - 1 : 0;
   si.nPage = static_cast<UINT>(rc.bottom - rc.top > 0 ? rc.bottom - rc.top : 1);
   si.nPos = g->scroll_y;
   SetScrollInfo(g->panel, SB_VERT, &si, TRUE);
   /* ShowScrollBar can re-enter through WM_SIZE; this pass already used the
    * post-change client rect, so the nested update is skipped. */
   g->updating_scrollbar = false;
}

void scroll_panel_to(Gui *g, int pos) {
   if (!g || !g->panel)
      return;
   RECT rc;
   GetClientRect(g->panel, &rc);
   const int client_h = rc.bottom - rc.top;
   const int row_h = sx(g, kRowHeight);
   const int content_h = static_cast<int>(g->params.size()) * row_h + sx(g, 8);
   const int max_scroll = content_h > client_h ? content_h - client_h : 0;
   if (pos < 0)
      pos = 0;
   if (pos > max_scroll)
      pos = max_scroll;
   g->scroll_y = pos;
   /* Move every row in a single deferred batch so the panel is repainted once
    * per scroll step instead of once per control.  WS_EX_COMPOSITED on the
    * panel composites the whole hierarchy off-screen, so no erase gap shows.
    * Do not pass SWP_NOREDRAW: the system must invalidate the old and new
    * child rectangles, otherwise ghost trails remain on the panel background. */
   static const UINT kMoveFlags = SWP_NOZORDER | SWP_NOACTIVATE;
   HDWP hdwp = BeginDeferWindowPos(static_cast<int>(g->params.size()) * 3);
   bool batch_ok = hdwp != nullptr;
   const int row_top = sx(g, 4);
   const int label_x = sx(g, kParamLabelX);
   const int label_w = sx(g, kParamLabelWidth);
   const int label_h = sx(g, 18);
   const int ctrl_x = sx(g, kParamCtrlX);
   const int slider_w = sx(g, kParamSliderWidth);
   const int slider_h = sx(g, 26);
   const int wide_w = sx(g, kParamWideWidth);
   const int choice_h = sx(g, 200);
   const int bool_h = sx(g, 24);
   const int value_x = sx(g, kParamValueX);
   const int value_w = sx(g, kParamValueWidth);
   for (size_t i = 0; batch_ok && i < g->params.size(); ++i) {
      GuiParam &row = g->params[i];
      const int y = row_top + static_cast<int>(i) * row_h - g->scroll_y;
      if (row.label)
         hdwp = DeferWindowPos(hdwp, row.label, nullptr, label_x, y + sx(g, 6), label_w,
                               label_h, kMoveFlags);
      if (hdwp && row.control) {
         if (row.kind == PARAM_FLOAT || row.kind == PARAM_FLOAT_DB) {
            hdwp = DeferWindowPos(hdwp, row.control, nullptr, ctrl_x, y + sx(g, 2), slider_w,
                                  slider_h, kMoveFlags);
         } else if (row.kind == PARAM_CHOICE) {
            hdwp = DeferWindowPos(hdwp, row.control, nullptr, ctrl_x, y + sx(g, 3), wide_w,
                                  choice_h, kMoveFlags);
         } else {
            hdwp = DeferWindowPos(hdwp, row.control, nullptr, ctrl_x, y + sx(g, 3), wide_w,
                                  bool_h, kMoveFlags);
         }
      }
      if (hdwp && row.readout)
         hdwp = DeferWindowPos(hdwp, row.readout, nullptr, value_x, y + sx(g, 6), value_w,
                               label_h, kMoveFlags);
      if (!hdwp)
         batch_ok = false;
   }
   if (batch_ok) {
      EndDeferWindowPos(hdwp);
   } else {
      /* Fallback: old one-by-one move if the batch could not be allocated. */
      for (size_t i = 0; i < g->params.size(); ++i) {
         GuiParam &row = g->params[i];
         const int y = row_top + static_cast<int>(i) * row_h - g->scroll_y;
         if (row.label)
            SetWindowPos(row.label, nullptr, label_x, y + sx(g, 6), label_w, label_h,
                         kMoveFlags);
         if (row.control) {
            if (row.kind == PARAM_FLOAT || row.kind == PARAM_FLOAT_DB) {
               SetWindowPos(row.control, nullptr, ctrl_x, y + sx(g, 2), slider_w, slider_h,
                            kMoveFlags);
            } else if (row.kind == PARAM_CHOICE) {
               SetWindowPos(row.control, nullptr, ctrl_x, y + sx(g, 3), wide_w, choice_h,
                            kMoveFlags);
            } else {
               SetWindowPos(row.control, nullptr, ctrl_x, y + sx(g, 3), wide_w, bool_h,
                            kMoveFlags);
            }
         }
         if (row.readout)
            SetWindowPos(row.readout, nullptr, value_x, y + sx(g, 6), value_w, label_h,
                         kMoveFlags);
      }
   }
   update_scrollbar(g);
}

void refresh_param_values(Gui *g) {
   if (!g || g->shown_engine < 0)
      return;
   const int engine = g->shown_engine;
   const clap_plugin_t *p = g->plugin->clap_plugin();
   const auto *params =
       static_cast<const clap_plugin_params_t *>(p->get_extension(p, CLAP_EXT_PARAMS));
   if (!params)
      return;
   for (GuiParam &row : g->params) {
      const ParamDef *pd = param_def(engine, row.index);
      if (!pd)
         continue;
      double v = 0.0;
      if (!params->get_value(p, param_id(engine, row.index), &v))
         v = default_param_value(*pd);
      row.current = v;
      if (row.kind == PARAM_BOOL) {
         SendMessageW(row.control, BM_SETCHECK, v >= 0.5 ? BST_CHECKED : BST_UNCHECKED, 0);
         SetWindowTextW(row.control, v >= 0.5 ? L"On" : L"Off");
      } else if (row.kind == PARAM_CHOICE) {
         int sel = static_cast<int>(std::floor(v + 0.5));
         SendMessageW(row.control, CB_SETCURSEL, static_cast<WPARAM>(sel), 0);
      } else {
         double frac = 0.0;
         if (pd->max_value > pd->min_value)
            frac = (clamp_param_value(*pd, v) - pd->min_value) / (pd->max_value - pd->min_value);
         int pos = static_cast<int>(std::floor(frac * kSliderSteps + 0.5));
         if (pos < 0)
            pos = 0;
         if (pos > kSliderSteps)
            pos = kSliderSteps;
         SendMessageW(row.control, TBM_SETPOS, TRUE, pos);
         set_readout(row, *pd, v);
      }
   }
}

void destroy_param_rows(Gui *g) {
   if (!g)
      return;
   if (g->tooltip) {
      DestroyWindow(g->tooltip);
      g->tooltip = nullptr;
   }
   for (GuiParam &row : g->params) {
      if (row.label)
         DestroyWindow(row.label);
      if (row.control)
         DestroyWindow(row.control);
      if (row.readout)
         DestroyWindow(row.readout);
   }
   g->params.clear();
   g->scroll_y = 0;
}

void create_param_rows(Gui *g, int engine) {
   destroy_param_rows(g);
   const EngineDef *ed = engine_def(engine);
   if (!ed || !g->panel)
      return;
   g->params.reserve(kMaxEngineParams);
   for (int i = 0; i < ed->param_count; ++i) {
      const ParamDef *pd = param_def(engine, i);
      if (!pd)
         break;
      GuiParam row;
      row.index = i;
      row.kind = pd->kind;
      row.tip = utf8_to_wide(pd->description);
      const int id = kParamControlIdBase + i;
      row.label = create_control(g, g->panel, L"STATIC",
                                 utf8_to_wide(pd->display_name).c_str(), SS_LEFT, 0, 0, 0,
                                 sx(g, kParamLabelWidth), sx(g, 18), 0);
      if (pd->kind == PARAM_BOOL) {
         row.control = create_control(g, g->panel, L"BUTTON", L"Off",
                                      BS_AUTOCHECKBOX | WS_TABSTOP, 0, 0, 0,
                                      sx(g, kParamWideWidth), sx(g, 24), id);
      } else if (pd->kind == PARAM_CHOICE) {
         row.control = create_control(g, g->panel, L"COMBOBOX", L"",
                                      CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, 0, 0,
                                      sx(g, kParamWideWidth), sx(g, 200), id);
         if (row.control) {
            for (int c = 0; c < pd->choice_count; ++c) {
               char text[192];
               format_param_value(*pd, static_cast<double>(c), text, sizeof(text));
               SendMessageW(row.control, CB_ADDSTRING, 0,
                            reinterpret_cast<LPARAM>(utf8_to_wide(text).c_str()));
            }
            SendMessageW(row.control, CB_SETDROPPEDWIDTH, sx(g, kParamWideWidth), 0);
         }
      } else {
         row.control = create_control(g, g->panel, TRACKBAR_CLASSW, L"",
                                      TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 0, 0, 0,
                                      sx(g, kParamSliderWidth), sx(g, 26), id);
         if (row.control) {
            SendMessageW(row.control, TBM_SETRANGE, TRUE, MAKELONG(0, kSliderSteps));
            SendMessageW(row.control, TBM_SETLINESIZE, 0, 10);
            SendMessageW(row.control, TBM_SETPAGESIZE, 0, 100);
         }
         row.readout = create_control(g, g->panel, L"STATIC", L"", SS_LEFT, 0, 0, 0,
                                      sx(g, kParamValueWidth), sx(g, 18), 0);
      }
      g->params.push_back(row);
   }

   g->tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                                WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT,
                                CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, g->hwnd, nullptr,
                                reinterpret_cast<HMODULE>(&__ImageBase), nullptr);
   if (g->tooltip) {
      if (g->font)
         SendMessageW(g->tooltip, WM_SETFONT, reinterpret_cast<WPARAM>(g->font), TRUE);
      SendMessageW(g->tooltip, TTM_SETMAXTIPWIDTH, 0, sx(g, 460));
      SendMessageW(g->tooltip, TTM_SETDELAYTIME, TTDT_INITIAL, 350);
      SendMessageW(g->tooltip, TTM_SETDELAYTIME, TTDT_RESHOW, 100);
      for (GuiParam &row : g->params) {
         add_tooltip(g->tooltip, g->panel, row.label, row.tip);
         add_tooltip(g->tooltip, g->panel, row.control, row.tip);
         if (row.readout)
            add_tooltip(g->tooltip, g->panel, row.readout, row.tip);
      }
   }
   refresh_param_values(g);
   scroll_panel_to(g, 0);
}

void handle_param_command(Gui *g, int id, int code, HWND ctl) {
   if (!g || g->updating || g->shown_engine < 0)
      return;
   const int idx = id - kParamControlIdBase;
   if (idx < 0 || idx >= static_cast<int>(g->params.size()))
      return;
   GuiParam &row = g->params[static_cast<size_t>(idx)];
   if (row.control != ctl)
      return;
   const clap_id pid = param_id(g->shown_engine, row.index);
   if (row.kind == PARAM_BOOL && code == BN_CLICKED) {
      double v = SendMessageW(row.control, BM_GETCHECK, 0, 0) == BST_CHECKED ? 1.0 : 0.0;
      SetWindowTextW(row.control, v >= 0.5 ? L"On" : L"Off");
      if (v != row.current) {
         row.current = v;
         g->plugin->gui_set_value(pid, v);
      }
   } else if (row.kind == PARAM_CHOICE && code == CBN_SELCHANGE) {
      LRESULT sel = SendMessageW(row.control, CB_GETCURSEL, 0, 0);
      if (sel != CB_ERR) {
         double v = static_cast<double>(sel);
         if (v != row.current) {
            row.current = v;
            g->plugin->gui_set_value(pid, v);
         }
      }
   }
}

void handle_param_hscroll(Gui *g, HWND ctl) {
   if (!g || g->updating || g->shown_engine < 0)
      return;
   for (GuiParam &row : g->params) {
      if (row.control != ctl)
         continue;
      const ParamDef *pd = param_def(g->shown_engine, row.index);
      if (!pd || (row.kind != PARAM_FLOAT && row.kind != PARAM_FLOAT_DB))
         return;
      LRESULT pos = SendMessageW(ctl, TBM_GETPOS, 0, 0);
      double frac = static_cast<double>(pos) / static_cast<double>(kSliderSteps);
      double v = pd->min_value + (pd->max_value - pd->min_value) * frac;
      v = clamp_param_value(*pd, v);
      if (std::fabs(v - row.current) > 1e-9) {
         row.current = v;
         set_readout(row, *pd, v);
         g->plugin->gui_set_value(param_id(g->shown_engine, row.index), v);
      }
      return;
   }
}

void create_controls(Gui *g) {
   const DWORD label_style = SS_LEFT;
   auto S = [g](int v) { return sx(g, v); };
   g->lbl_engine = create_control(g, g->hwnd, L"STATIC", L"Engine:", label_style, 0, S(16), S(15),
                                  S(56), S(20), 0);
   g->cmb_engine = create_control(g, g->hwnd, L"COMBOBOX", L"",
                                  CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, S(76), S(11),
                                  S(320), S(240), IDC_ENGINE_COMBO);
   g->bmp_engine = create_control(g, g->hwnd, L"STATIC", L"", SS_BITMAP | SS_CENTERIMAGE, 0,
                                  S(593), S(8), S(111), S(47), IDC_ENGINE_LOGO);
   if (g->bmp_engine)
      SendMessageW(g->bmp_engine, STM_SETIMAGE, IMAGE_BITMAP,
                   reinterpret_cast<LPARAM>(g->engine_bitmaps[ENGINE_WOWHD]));
   g->lbl_desc = create_control(g, g->hwnd, L"STATIC", L"", label_style, 0, S(16), S(43), S(560),
                                S(64), 0);

   g->grp_params = create_control(g, g->hwnd, L"BUTTON", L"Engine parameters", BS_GROUPBOX, 0,
                                  S(12), S(116), S(kGuiWidth - 24), S(396), 0);
   /* WS_EX_COMPOSITED composites the panel and all row controls off-screen,
    * which removes the erase/repaint flicker while scrolling. */
   g->panel = create_control(g, g->hwnd, kPanelClass, L"", WS_VSCROLL | WS_CLIPCHILDREN,
                             WS_EX_CONTROLPARENT | WS_EX_COMPOSITED, S(24), S(136), S(672),
                             S(368), 0);

   g->grp_config = create_control(g, g->hwnd, L"BUTTON", L"Engine loading", BS_GROUPBOX, 0,
                                  S(12), S(518), S(kGuiWidth - 24), S(116), 0);
   g->lbl_mode = create_control(g, g->hwnd, L"STATIC", L"Load mode:", label_style, 0, S(24),
                                S(548), S(72), S(20), 0);
   g->cmb_mode = create_control(g, g->hwnd, L"COMBOBOX", L"",
                                CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, S(100), S(544),
                                S(300), S(160), IDC_MODE_COMBO);
   g->lbl_path = create_control(g, g->hwnd, L"STATIC", L"DLL path:", label_style, 0, S(24),
                                S(581), S(72), S(20), 0);
   g->edt_path = create_control(g, g->hwnd, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP,
                                WS_EX_CLIENTEDGE, S(100), S(577), S(470), S(24), IDC_PATH_EDIT);
   g->btn_browse = create_control(g, g->hwnd, L"BUTTON", L"Browse...",
                                  BS_PUSHBUTTON | WS_TABSTOP, 0, S(580), S(576), S(116), S(26),
                                  IDC_BROWSE_BUTTON);
   g->lbl_hint = create_control(
       g, g->hwnd, L"STATIC", L"Leave blank for the bundled DLL. Auto falls back to COM.",
       label_style, 0, S(100), S(606), S(560), S(18), 0);
   g->btn_apply = create_control(g, g->hwnd, L"BUTTON", L"Apply && Reload",
                                 BS_PUSHBUTTON | WS_TABSTOP, 0, S(560), S(543), S(136), S(26),
                                 IDC_APPLY_BUTTON);

   g->lbl_status = create_control(g, g->hwnd, L"STATIC", L"Status:", label_style, 0, S(16),
                                  S(648), S(50), S(20), 0);
   g->edt_status = create_control(g, g->hwnd, L"EDIT", L"",
                                  ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL |
                                      WS_TABSTOP,
                                  WS_EX_CLIENTEDGE, S(72), S(638), S(632), S(42),
                                  IDC_STATUS_EDIT);

   g->grp_about = create_control(g, g->hwnd, L"BUTTON", L"About", BS_GROUPBOX, 0, S(12), S(684),
                                 S(kGuiWidth - 24), S(100), 0);
   g->bmp_srs = create_control(g, g->hwnd, L"STATIC", L"", SS_BITMAP | SS_CENTERIMAGE, 0, S(24),
                               S(703), S(120), S(38), IDC_ABOUT_LOGO);
   if (g->bmp_srs)
      SendMessageW(g->bmp_srs, STM_SETIMAGE, IMAGE_BITMAP,
                   reinterpret_cast<LPARAM>(g->srs_bitmap));
   g->lbl_about = create_control(g, g->hwnd, L"STATIC", kAboutText, SS_LEFT, 0, S(156), S(696),
                                 S(544), S(78), IDC_ABOUT_TEXT);
}

void populate_combos(Gui *g) {
   if (!g || !g->cmb_engine || !g->cmb_mode)
      return;
   /* Mode order matches LoadMode enum (auto, path, com). */
   for (int e = 0; e < ENGINE_COUNT; ++e) {
      if (!engine_available(e))
         continue;
      const EngineDef *ed = engine_def(e);
      std::wstring name = utf8_to_wide(ed ? ed->name : "");
      LRESULT item = SendMessageW(g->cmb_engine, CB_ADDSTRING, 0,
                                  reinterpret_cast<LPARAM>(name.c_str()));
      if (item >= 0)
         SendMessageW(g->cmb_engine, CB_SETITEMDATA, static_cast<WPARAM>(item),
                      static_cast<LPARAM>(e));
   }
   SendMessageW(g->cmb_mode, CB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(L"Auto (bundled/path DLL, then COM fallback)"));
   SendMessageW(g->cmb_mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Path only (direct DLL)"));
   SendMessageW(g->cmb_mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"COM only (CoCreateInstance)"));
}

void destroy_main_controls(Gui *g) {
   HWND *handles[] = {&g->lbl_engine, &g->cmb_engine, &g->bmp_engine, &g->lbl_desc,
                      &g->grp_params,  &g->grp_config, &g->lbl_mode,   &g->cmb_mode,
                      &g->lbl_path,    &g->edt_path,   &g->btn_browse, &g->lbl_hint,
                      &g->btn_apply,   &g->lbl_status, &g->edt_status, &g->grp_about,
                      &g->bmp_srs,     &g->lbl_about,  &g->panel};
   for (HWND *h : handles) {
      if (*h) {
         DestroyWindow(*h);
         *h = nullptr;
      }
   }
}

void resize_gui_window(Gui *g) {
   if (!g || !g->hwnd)
      return;
   const int cw = sx(g, kGuiWidth);
   const int ch = sx(g, kGuiHeight);
   if (g->floating) {
      const DWORD style = static_cast<DWORD>(GetWindowLongW(g->hwnd, GWL_STYLE));
      const DWORD ex_style = static_cast<DWORD>(GetWindowLongW(g->hwnd, GWL_EXSTYLE));
      RECT wr;
      wr.left = 0;
      wr.top = 0;
      wr.right = cw;
      wr.bottom = ch;
      adjust_window_rect_for_dpi(&wr, style, FALSE, ex_style, g->dpi);
      SetWindowPos(g->hwnd, nullptr, 0, 0, wr.right - wr.left, wr.bottom - wr.top,
                   SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
   } else {
      SetWindowPos(g->hwnd, nullptr, 0, 0, cw, ch, SWP_NOZORDER | SWP_NOACTIVATE);
   }
}

void apply_gui_scale(Gui *g, float new_scale, int new_dpi, bool resize_self) {
   if (!g || !g->hwnd)
      return;
   if (!(new_scale > 0.0f))
      new_scale = 1.0f;
   new_scale = std::clamp(new_scale, 0.5f, 4.0f);
   if (new_dpi <= 0)
      new_dpi = static_cast<int>(std::lround(96.0 * static_cast<double>(new_scale)));
   if (std::fabs(new_scale - g->scale) < 1e-5f && new_dpi == g->dpi)
      return;
   const float old_scale = g->scale > 0.0f ? g->scale : 1.0f;
   const int saved_scroll = g->scroll_y;
   g->updating = true;
   destroy_param_rows(g);
   destroy_main_controls(g);
   free_gui_font(g);
   free_gui_bitmaps(g);
   g->scale = new_scale;
   g->dpi = new_dpi;
   init_gui_font(g);
   init_gui_bitmaps(g);
   g->shown_engine = -1;
   create_controls(g);
   if (g->panel)
      SRS_SET_LONG_PTR(g->panel, GWLP_USERDATA, g);
   populate_combos(g);
   if (resize_self)
      resize_gui_window(g);
   g->updating = false;
   gui_refresh_win32(g);
   const int new_scroll = static_cast<int>(std::lround(
       static_cast<double>(saved_scroll) * static_cast<double>(new_scale) /
       static_cast<double>(old_scale)));
   scroll_panel_to(g, new_scroll);
   InvalidateRect(g->hwnd, nullptr, TRUE);
}

std::wstring get_window_text(HWND h) {
   if (!h)
      return std::wstring();
   int n = GetWindowTextLengthW(h);
   if (n <= 0)
      return std::wstring();
   std::vector<wchar_t> buf(static_cast<size_t>(n) + 1, L'\0');
   GetWindowTextW(h, buf.data(), n + 1);
   return std::wstring(buf.data(), static_cast<size_t>(n));
}

std::wstring trim_wide(const std::wstring &s) {
   size_t a = 0, b = s.size();
   while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r' || s[a] == L'\n'))
      ++a;
   while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r' || s[b - 1] == L'\n'))
      --b;
   return s.substr(a, b - a);
}

void on_browse(Gui *g) {
   std::vector<wchar_t> file(4096, L'\0');
   std::wstring current = get_window_text(g->edt_path);
   if (!current.empty() && current.size() < file.size() - 1)
      std::memcpy(file.data(), current.c_str(), (current.size() + 1) * sizeof(wchar_t));
   OPENFILENAMEW ofn;
   std::memset(&ofn, 0, sizeof(ofn));
   ofn.lStructSize = sizeof(ofn);
   ofn.hwndOwner = g->hwnd;
   ofn.lpstrFilter = L"Engine DLLs (*.dll)\0*.dll\0All files (*.*)\0*.*\0";
   ofn.nFilterIndex = 1;
   ofn.lpstrFile = file.data();
   ofn.nMaxFile = static_cast<DWORD>(file.size());
   ofn.lpstrTitle = L"Select an SRS engine DLL";
   ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
   if (GetOpenFileNameW(&ofn))
      SetWindowTextW(g->edt_path, file.data());
}

void on_apply(Gui *g) {
   int engine = g->plugin->gui_current_engine();
   int mode = static_cast<int>(SendMessageW(g->cmb_mode, CB_GETCURSEL, 0, 0));
   if (mode < 0 || mode > 2)
      mode = 0;
   std::wstring path = trim_wide(get_window_text(g->edt_path));
   SetWindowTextW(g->edt_path, path.c_str());
   g->plugin->gui_apply_config(engine, mode, path);
}

void on_engine_changed(Gui *g) {
   if (g->updating)
      return;
   int sel = static_cast<int>(SendMessageW(g->cmb_engine, CB_GETCURSEL, 0, 0));
   if (sel < 0)
      return;
   int engine = static_cast<int>(SendMessageW(g->cmb_engine, CB_GETITEMDATA, sel, 0));
   if (engine < 0 || engine >= ENGINE_COUNT || !engine_available(engine))
      return;
   if (engine != g->plugin->gui_current_engine())
      g->plugin->gui_select_engine(engine);
   else
      gui_refresh_win32(g);
}

void notify_floating_closed(Gui *g) {
   const clap_host_t *h = g->plugin->host();
   if (!h || !h->get_extension)
      return;
   const clap_host_gui_t *hg =
       static_cast<const clap_host_gui_t *>(h->get_extension(h, CLAP_EXT_GUI));
   if (hg && hg->closed)
      hg->closed(h, false);
}

} // namespace

void gui_shutdown_win32() {
   if (g_panel_class_atom) {
      UnregisterClassW(kPanelClass, reinterpret_cast<HMODULE>(&__ImageBase));
      g_panel_class_atom = 0;
   }
   if (g_class_atom) {
      UnregisterClassW(kWindowClass, reinterpret_cast<HMODULE>(&__ImageBase));
      g_class_atom = 0;
   }
}

LRESULT CALLBACK param_panel_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
   Gui *g = reinterpret_cast<Gui *>(SRS_GET_LONG_PTR(hwnd, GWLP_USERDATA));
   switch (msg) {
   case WM_NCCREATE: {
      CREATESTRUCTW *cs = reinterpret_cast<CREATESTRUCTW *>(lparam);
      SRS_SET_LONG_PTR(hwnd, GWLP_USERDATA, cs->lpCreateParams);
      return TRUE;
   }
   case WM_CTLCOLORSTATIC: {
      HDC dc = reinterpret_cast<HDC>(wparam);
      SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
      SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
      return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
   }
   case WM_ERASEBKGND: {
      RECT rc;
      GetClientRect(hwnd, &rc);
      FillRect(reinterpret_cast<HDC>(wparam), &rc, GetSysColorBrush(COLOR_BTNFACE));
      return 1;
   }
   case WM_SIZE: {
      /* Host resize / scrollbar visibility change: keep the page size in sync. */
      if (g)
         update_scrollbar(g);
      return 0;
   }
   case WM_VSCROLL: {
      if (!g)
         return 0;
      SCROLLINFO si;
      std::memset(&si, 0, sizeof(si));
      si.cbSize = sizeof(si);
      si.fMask = SIF_ALL;
      GetScrollInfo(hwnd, SB_VERT, &si);
      int pos = g->scroll_y;
      switch (LOWORD(wparam)) {
      case SB_LINEUP:
         pos -= sx(g, kRowHeight);
         break;
      case SB_LINEDOWN:
         pos += sx(g, kRowHeight);
         break;
      case SB_PAGEUP:
         pos -= static_cast<int>(si.nPage);
         break;
      case SB_PAGEDOWN:
         pos += static_cast<int>(si.nPage);
         break;
      case SB_TOP:
         pos = 0;
         break;
      case SB_BOTTOM:
         pos = si.nMax;
         break;
      case SB_THUMBTRACK:
      case SB_THUMBPOSITION:
         pos = si.nTrackPos;
         break;
      default:
         break;
      }
      scroll_panel_to(g, pos);
      return 0;
   }
   case WM_MOUSEWHEEL: {
      if (!g)
         return 0;
      g->wheel_remainder += GET_WHEEL_DELTA_WPARAM(wparam);
      const int lines = g->wheel_remainder / WHEEL_DELTA;
      if (lines != 0) {
         g->wheel_remainder -= lines * WHEEL_DELTA;
         scroll_panel_to(g, g->scroll_y - lines * 3 * sx(g, kRowHeight));
      }
      return 0;
   }
   case WM_COMMAND:
      if (g) {
         handle_param_command(g, LOWORD(wparam), HIWORD(wparam), reinterpret_cast<HWND>(lparam));
         return 0;
      }
      break;
   case WM_HSCROLL:
      if (g) {
         handle_param_hscroll(g, reinterpret_cast<HWND>(lparam));
         return 0;
      }
      break;
   default:
      break;
   }
   return DefWindowProcW(hwnd, msg, wparam, lparam);
}

LRESULT CALLBACK gui_window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
   Gui *g = reinterpret_cast<Gui *>(SRS_GET_LONG_PTR(hwnd, GWLP_USERDATA));
   switch (msg) {
   case WM_NCCREATE: {
      CREATESTRUCTW *cs = reinterpret_cast<CREATESTRUCTW *>(lparam);
      SRS_SET_LONG_PTR(hwnd, GWLP_USERDATA, cs->lpCreateParams);
      return TRUE;
   }
   case WM_CREATE: {
      g = reinterpret_cast<Gui *>(reinterpret_cast<CREATESTRUCTW *>(lparam)->lpCreateParams);
      if (!g)
         return -1;
      g->hwnd = hwnd;
      create_controls(g);
      if (g->panel)
         SRS_SET_LONG_PTR(g->panel, GWLP_USERDATA, g);
      return 0;
   }
   case WM_DPICHANGED: {
      if (!g)
         break;
      const UINT new_dpi = HIWORD(wparam);
      if (!(g->host_scale > 0.0) && new_dpi > 0)
         apply_gui_scale(g, static_cast<float>(new_dpi) / 96.0f, static_cast<int>(new_dpi),
                         false);
      const RECT *suggested = reinterpret_cast<const RECT *>(lparam);
      if (suggested)
         SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                      suggested->right - suggested->left, suggested->bottom - suggested->top,
                      SWP_NOZORDER | SWP_NOACTIVATE);
      return 0;
   }
   case WM_DPICHANGED_AFTERPARENT: {
      if (g && !(g->host_scale > 0.0)) {
         const int new_dpi = window_dpi(hwnd);
         if (new_dpi > 0 && new_dpi != g->dpi)
            apply_gui_scale(g, static_cast<float>(new_dpi) / 96.0f, new_dpi, true);
      }
      return 0;
   }
   case WM_COMMAND: {
      if (!g)
         break;
      const int id = LOWORD(wparam);
      const int code = HIWORD(wparam);
      if (id == IDC_ENGINE_COMBO && code == CBN_SELCHANGE) {
         on_engine_changed(g);
         return 0;
      }
      if (id == IDC_BROWSE_BUTTON && code == BN_CLICKED) {
         on_browse(g);
         return 0;
      }
      if (id == IDC_APPLY_BUTTON && code == BN_CLICKED) {
         on_apply(g);
         return 0;
      }
      break;
   }
   case WM_APP_REFRESH:
      if (g)
         gui_refresh_win32(g);
      return 0;
   case WM_CLOSE:
      if (g) {
         if (g->floating) {
            ShowWindow(hwnd, SW_HIDE);
            notify_floating_closed(g);
         }
         return 0;
      }
      break;
   case WM_DESTROY:
      if (g)
         g->hwnd = nullptr;
      return 0;
   default:
      break;
   }
   return DefWindowProcW(hwnd, msg, wparam, lparam);
}

bool gui_is_api_supported_win32(const char *api, bool is_floating) {
   if (api && std::strcmp(api, CLAP_WINDOW_API_WIN32) == 0)
      return true;
   if (is_floating && (!api || !api[0]))
      return true;
   return false;
}

Gui *gui_create_win32(Plugin *plugin, bool is_floating, double preferred_scale) {
   if (!plugin)
      return nullptr;
   INITCOMMONCONTROLSEX icc;
   icc.dwSize = sizeof(icc);
   icc.dwICC = ICC_BAR_CLASSES | ICC_WIN95_CLASSES;
   InitCommonControlsEx(&icc);
   ensure_class();
   if (!g_class_atom || !g_panel_class_atom)
      return nullptr;
   Gui *g = new Gui();
   g->plugin = plugin;
   g->floating = is_floating;
   g->shown_engine = -1;
   if (preferred_scale > 0.0 && std::isfinite(preferred_scale)) {
      const double clamped = std::clamp(preferred_scale, 0.5, 4.0);
      g->host_scale = clamped;
      g->scale = static_cast<float>(clamped);
      g->dpi = static_cast<int>(std::lround(96.0 * clamped));
   } else {
      g->dpi = window_dpi(nullptr);
      g->scale = static_cast<float>(static_cast<double>(g->dpi) / 96.0);
      g->host_scale = 0.0;
   }
   init_gui_font(g);
   init_gui_bitmaps(g);

   /* Do not add WS_CLIPCHILDREN here: BS_GROUPBOX does not fill its own
    * interior, so the parent must erase the background behind it or the group
    * box shows up as a white block on the grey dialog. */
   DWORD style = is_floating ? (WS_POPUP | WS_CAPTION | WS_SYSMENU) : WS_CHILD;
   DWORD ex_style = is_floating ? WS_EX_APPWINDOW : 0;
   RECT wr;
   wr.left = 0;
   wr.top = 0;
   wr.right = static_cast<LONG>(sx(g, kGuiWidth));
   wr.bottom = static_cast<LONG>(sx(g, kGuiHeight));
   adjust_window_rect_for_dpi(&wr, style, FALSE, ex_style, g->dpi);
   int w = wr.right - wr.left;
   int h = wr.bottom - wr.top;
   HWND hwnd = CreateWindowExW(ex_style, kWindowClass, kWindowTitle, style, CW_USEDEFAULT,
                               CW_USEDEFAULT, w, h, is_floating ? nullptr : GetDesktopWindow(),
                               nullptr, reinterpret_cast<HMODULE>(&__ImageBase), g);
   if (!hwnd) {
      free_gui_bitmaps(g);
      free_gui_font(g);
      delete g;
      return nullptr;
   }
   g->hwnd = hwnd;
   populate_combos(g);
   gui_refresh_win32(g);
   return g;
}

void gui_destroy_win32(Gui *g) {
   if (!g)
      return;
   destroy_param_rows(g);
   if (g->hwnd) {
      HWND hwnd = g->hwnd;
      g->hwnd = nullptr;
      SRS_SET_LONG_PTR(hwnd, GWLP_USERDATA, 0);
      DestroyWindow(hwnd);
   }
   free_gui_bitmaps(g);
   free_gui_font(g);
   delete g;
}

void gui_refresh_win32(Gui *g) {
   if (!g || !g->hwnd)
      return;
   g->updating = true;
   int cur = g->plugin->gui_current_engine();
   if (cur < 0 || cur >= ENGINE_COUNT || !engine_available(cur))
      cur = ENGINE_WOWHD;
   int combo_sel = -1;
   const LRESULT combo_count = SendMessageW(g->cmb_engine, CB_GETCOUNT, 0, 0);
   for (LRESULT i = 0; i < combo_count; ++i) {
      if (static_cast<int>(SendMessageW(g->cmb_engine, CB_GETITEMDATA, static_cast<WPARAM>(i), 0)) ==
          cur) {
         combo_sel = static_cast<int>(i);
         break;
      }
   }
   SendMessageW(g->cmb_engine, CB_SETCURSEL, static_cast<WPARAM>(combo_sel), 0);
   update_engine_logo(g, cur);
   std::wstring desc = utf8_to_wide(Plugin::engine_description(cur));
   SetWindowTextW(g->lbl_desc, desc.c_str());

   int mode = g->plugin->gui_config_mode(cur);
   if (mode < 0 || mode > 2)
      mode = 0;
   SendMessageW(g->cmb_mode, CB_SETCURSEL, static_cast<WPARAM>(mode), 0);
   std::wstring path = g->plugin->gui_config_path(cur);
   SetWindowTextW(g->edt_path, path.c_str());
   if (g->shown_engine != cur) {
      g->shown_engine = cur;
      create_param_rows(g, cur);
   } else {
      refresh_param_values(g);
   }

   std::wstring status = utf8_to_wide(g->plugin->gui_status_text());
   SetWindowTextW(g->edt_status, status.c_str());
   g->updating = false;
}

bool gui_show_win32(Gui *g, bool show) {
   if (!g || !g->hwnd)
      return false;
   if (show) {
      ShowWindow(g->hwnd, SW_SHOW);
      UpdateWindow(g->hwnd);
      gui_refresh_win32(g);
   } else {
      ShowWindow(g->hwnd, SW_HIDE);
   }
   return true;
}

bool gui_set_parent_win32(Gui *g, void *parent_hwnd) {
   if (!g || !g->hwnd || !parent_hwnd || g->floating)
      return false;
   SetLastError(0);
   if (!SetParent(g->hwnd, reinterpret_cast<HWND>(parent_hwnd)) && GetLastError())
      return false;
   g->parent_hwnd = parent_hwnd;
   if (!(g->host_scale > 0.0)) {
      const int pdpi = window_dpi(reinterpret_cast<HWND>(parent_hwnd));
      if (pdpi > 0 && pdpi != g->dpi)
         apply_gui_scale(g, static_cast<float>(pdpi) / 96.0f, pdpi, false);
   }
   SetWindowPos(g->hwnd, nullptr, 0, 0, sx(g, kGuiWidth), sx(g, kGuiHeight),
                SWP_NOZORDER | SWP_NOACTIVATE);
   return true;
}

bool gui_set_transient_win32(Gui *g, void *parent_hwnd) {
   if (!g || !g->hwnd || !parent_hwnd || !g->floating)
      return false;
#ifdef _WIN64
   SetWindowLongPtrW(g->hwnd, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(parent_hwnd));
#else
   SetWindowLongW(g->hwnd, GWLP_HWNDPARENT, static_cast<LONG>(reinterpret_cast<LONG_PTR>(parent_hwnd)));
#endif
   return true;
}

void gui_suggest_title_win32(Gui *g, const char *title) {
   if (!g || !g->hwnd)
      return;
   std::wstring t = utf8_to_wide(title ? title : "");
   SetWindowTextW(g->hwnd, t.empty() ? kWindowTitle : t.c_str());
}

bool gui_get_size_win32(Gui *g, uint32_t *width, uint32_t *height) {
   if (!g || !width || !height)
      return false;
   *width = static_cast<uint32_t>(std::max(1, sx(g, kGuiWidth)));
   *height = static_cast<uint32_t>(std::max(1, sx(g, kGuiHeight)));
   return true;
}

bool gui_set_scale_win32(Gui *g, double scale) {
   if (!g || !(scale > 0.0) || !std::isfinite(scale))
      return false;
   const double clamped = std::clamp(scale, 0.5, 4.0);
   g->host_scale = clamped;
   const int new_dpi = static_cast<int>(std::lround(96.0 * clamped));
   apply_gui_scale(g, static_cast<float>(clamped), new_dpi, true);
   return true;
}

bool gui_preferred_size_for_window_win32(void *parent_hwnd, uint32_t *width, uint32_t *height) {
   if (!width || !height)
      return false;
   const int dpi = window_dpi(parent_hwnd ? static_cast<HWND>(parent_hwnd) : nullptr);
   const double scale = dpi > 0 ? static_cast<double>(dpi) / 96.0 : 1.0;
   *width = static_cast<uint32_t>(std::max(1, sx_for_scale(kGuiWidth, scale)));
   *height = static_cast<uint32_t>(std::max(1, sx_for_scale(kGuiHeight, scale)));
   return true;
}

} // namespace srs
