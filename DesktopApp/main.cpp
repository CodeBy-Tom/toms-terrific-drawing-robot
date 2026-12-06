#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <string>
#include <vector>

#include "ble.h"
#include "svg.h"

#ifdef _MSC_VER
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "ole32.lib")
#endif

namespace {

constexpr int IDC_CONNECT = 100;
constexpr int IDC_UPLOAD_FILE = 101;
constexpr int IDC_LOD = 102;
constexpr int IDC_UPLOAD = 105;
constexpr int IDC_CANCEL = 106;
constexpr int IDC_BLE_STATUS = 108;
constexpr int IDC_SCALE = 109;
constexpr int IDC_SCALE_PCT = 110;
constexpr UINT WM_LEAVE_SCALE = WM_APP + 8;

// Finest trace is the 0.4 mm pen. The rough end is 32 mm
constexpr double kPenMm = 0.4;
constexpr double kRoughMm = 32.0;
constexpr int kLodMax = 1000;

// A5 sheet. The pen stays out of 5 mm at the sides and 8 mm at the top and bottom
constexpr double kA5WidthMm = 148.0;
constexpr double kA5HeightMm = 210.0;
constexpr double kKeepSideMm = 5.0;
constexpr double kKeepEndMm = 8.0;
constexpr double kSafeLeftMm = kKeepSideMm;
constexpr double kSafeRightMm = kA5WidthMm - kKeepSideMm;
constexpr double kSafeBottomMm = kKeepEndMm;
constexpr double kSafeTopMm = kA5HeightMm - kKeepEndMm;
constexpr double kScaleMin = 0.01;
constexpr double kScaleMax = 5.0;
constexpr int kScaleSliderMax = 1000;

struct App {
    HINSTANCE hinst = nullptr;
    HWND hwnd = nullptr;
    HWND canvas = nullptr;
    HWND connectBtn = nullptr;
    HWND bleStatus = nullptr;
    HWND fileBtn = nullptr;
    HWND lodLabel = nullptr;
    HWND lodSlider = nullptr;
    HWND scaleLabel = nullptr;
    HWND scaleEdit = nullptr;
    HWND scaleUnit = nullptr;
    HWND scaleSlider = nullptr;
    WNDPROC scaleEditProc = nullptr;
    bool scaleIgnoreEdit = false;
    HWND uploadBtn = nullptr;
    HWND cancelBtn = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    bool connected = false;
    bool sending = false;
    std::wstring svgFile;
    SvgTrace trace;
    double plotScale = 1.0;
    ULONG_PTR gdiToken = 0;
};

App g;

int Scale(int px) {
    return MulDiv(px, static_cast<int>(g.dpi), 96);
}

void MakeFont() {
    if (g.font) {
        DeleteObject(g.font);
    }
    g.font = CreateFontW(
        -MulDiv(9, static_cast<int>(g.dpi), 72),
        0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}

void ApplyFont() {
    const HWND controls[] = {
        g.connectBtn, g.bleStatus, g.fileBtn, g.lodLabel, g.scaleLabel, g.scaleEdit, g.scaleUnit,
        g.uploadBtn, g.cancelBtn
    };
    for (HWND control : controls) {
        if (control) {
            SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(g.font), TRUE);
        }
    }
}

void Layout(HWND hwnd) {
    RECT rc{};
    GetClientRect(hwnd, &rc);

    const int margin = Scale(16);
    const int panel = Scale(300);
    const int buttonH = Scale(34);
    const int gap = Scale(10);

    int availW = rc.right - panel - margin * 3;
    int availH = rc.bottom - margin * 2;
    if (availW < Scale(80)) {
        availW = Scale(80);
    }
    if (availH < Scale(80)) {
        availH = Scale(80);
    }

    RECT edge{0, 0, 0, 0};
    const DWORD canvasStyle = WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS;
    AdjustWindowRectEx(&edge, canvasStyle, FALSE, WS_EX_CLIENTEDGE);
    const int frameW = edge.right - edge.left;
    const int frameH = edge.bottom - edge.top;
    int fitW = availW - frameW;
    int fitH = availH - frameH;
    if (fitW < 1) fitW = 1;
    if (fitH < 1) fitH = 1;

    // A5 sheet, portrait: 148 mm by 210 mm
    double pageW = fitW;
    double pageH = pageW * kA5HeightMm / kA5WidthMm;
    if (pageH > fitH) {
        pageH = fitH;
        pageW = pageH * kA5WidthMm / kA5HeightMm;
    }
    const int clientW = static_cast<int>(pageW);
    const int clientH = static_cast<int>(pageH);
    const int canvasW = clientW + frameW;
    const int canvasH = clientH + frameH;
    const int canvasX = margin + (availW - canvasW) / 2;
    const int canvasY = margin + (availH - canvasH) / 2;
    SetWindowPos(g.canvas, nullptr, canvasX, canvasY, canvasW, canvasH, SWP_NOZORDER);

    int x = margin + availW + margin;
    int y = margin;
    int width = rc.right - x - margin;
    if (width < Scale(160)) {
        width = Scale(160);
    }

    auto place = [&](HWND control, int height) {
        if (!control) {
            return;
        }
        SetWindowPos(control, nullptr, x, y, width, height, SWP_NOZORDER);
        y += height + gap;
    };

    place(g.connectBtn, buttonH);
    place(g.bleStatus, Scale(40));
    place(g.fileBtn, buttonH);
    place(g.lodLabel, Scale(22));
    place(g.lodSlider, Scale(28));
    {
        const int rowH = Scale(26);
        const int editW = Scale(78);
        const int unitW = Scale(28);
        const int labelW = width - editW - unitW;
        SetWindowPos(g.scaleLabel, nullptr, x, y, labelW > Scale(48) ? labelW : Scale(48), rowH, SWP_NOZORDER);
        SetWindowPos(g.scaleEdit, nullptr, x + width - editW - unitW, y, editW, rowH, SWP_NOZORDER);
        SetWindowPos(g.scaleUnit, nullptr, x + width - unitW, y, unitW, rowH, SWP_NOZORDER);
        y += rowH + gap;
    }
    place(g.scaleSlider, Scale(28));
    place(g.uploadBtn, buttonH);
    place(g.cancelBtn, buttonH);
}

int LodPos() {
    int pos = static_cast<int>(SendMessageW(g.lodSlider, TBM_GETPOS, 0, 0));
    if (pos < 0) pos = 0;
    if (pos > kLodMax) pos = kLodMax;
    return pos;
}

double LodMm() {
    const double rough = 1.0 - static_cast<double>(LodPos()) / static_cast<double>(kLodMax);
    return kPenMm * std::pow(kRoughMm / kPenMm, rough);
}

void ShowLod() {
    const double mm = LodMm();
    const wchar_t* note = L"";
    if (mm < 0.55) {
        note = L"   pen";
    }
    wchar_t text[64];
    swprintf(text, 64, L"LOD  %.2f mm%s", mm, note);
    SetWindowTextW(g.lodLabel, text);
}

int ScaleSliderPos() {
    int pos = static_cast<int>(SendMessageW(g.scaleSlider, TBM_GETPOS, 0, 0));
    if (pos < 0) pos = 0;
    if (pos > kScaleSliderMax) pos = kScaleSliderMax;
    return pos;
}

double PlotScale() {
    return g.plotScale;
}

void FormatScale(double scale, wchar_t* text, size_t count) {
    const double pct = scale * 100.0;
    wchar_t raw[64];
    swprintf(raw, 64, L"%.2f", pct);
    wchar_t* dot = wcschr(raw, L'.');
    if (dot) {
        wchar_t* end = raw + wcslen(raw);
        while (end > dot && end[-1] == L'0') {
            --end;
        }
        if (end > dot && end[-1] == L'.') {
            --end;
        }
        *end = 0;
    }
    wcsncpy(text, raw, count - 1);
    text[count - 1] = 0;
}

void ShowScale(bool force = false) {
    if (!g.scaleEdit || (!force && GetFocus() == g.scaleEdit)) {
        return;
    }
    wchar_t text[64];
    FormatScale(PlotScale(), text, 64);
    SetWindowTextW(g.scaleEdit, text);
}

bool DrawingBounds(const SvgTrace& trace, double& minX, double& minY, double& maxX, double& maxY) {
    bool any = false;
    for (const SvgStroke& stroke : trace.strokes) {
        for (const SvgPoint& point : stroke.points) {
            if (!any) {
                minX = maxX = point.x;
                minY = maxY = point.y;
                any = true;
            } else {
                if (point.x < minX) minX = point.x;
                if (point.y < minY) minY = point.y;
                if (point.x > maxX) maxX = point.x;
                if (point.y > maxY) maxY = point.y;
            }
        }
    }
    return any;
}

// Scale that puts the whole drawing inside the keep-out
double FitScale(const SvgTrace& trace) {
    double minX = 0, minY = 0, maxX = 0, maxY = 0;
    if (!DrawingBounds(trace, minX, minY, maxX, maxY)) {
        return kScaleMin;
    }
    const double width = (maxX - minX) * trace.mmPerUnit;
    const double height = (maxY - minY) * trace.mmPerUnit;
    if (width < 1e-9 || height < 1e-9) {
        return kScaleMin;
    }
    const double safeW = kSafeRightMm - kSafeLeftMm;
    const double safeH = kSafeTopMm - kSafeBottomMm;
    return std::min(safeW / width, safeH / height);
}

double ScaleFloor() {
    return kScaleMin;
}

void SyncScaleSlider() {
    const double floor = ScaleFloor();
    if (g.plotScale < floor) {
        g.plotScale = floor;
    }
    if (g.plotScale > kScaleMax) {
        g.plotScale = kScaleMax;
    }
    const double t = std::log(g.plotScale / floor) / std::log(kScaleMax / floor);
    int pos = static_cast<int>(std::lround(t * kScaleSliderMax));
    if (pos < 0) pos = 0;
    if (pos > kScaleSliderMax) pos = kScaleSliderMax;
    SendMessageW(g.scaleSlider, TBM_SETPOS, TRUE, pos);
    ShowScale();
}

void ApplyScaleEdit() {
    wchar_t text[64] = {};
    GetWindowTextW(g.scaleEdit, text, 64);
    for (wchar_t* ch = text; *ch; ++ch) {
        if (*ch == L',') {
            *ch = L'.';
        }
    }
    wchar_t* end = nullptr;
    const double pct = wcstod(text, &end);
    if (end == text || pct != pct) {
        ShowScale(true);
        return;
    }
    g.plotScale = pct / 100.0;
    SyncScaleSlider();
    ShowScale(true);
    InvalidateRect(g.canvas, nullptr, FALSE);
}

LRESULT CALLBACK ScaleEditProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_GETDLGCODE) {
        LRESULT code = CallWindowProcW(g.scaleEditProc, hwnd, msg, wParam, lParam);
        if (wParam == VK_RETURN || wParam == VK_ESCAPE) {
            code |= DLGC_WANTMESSAGE;
        }
        return code;
    }
    if ((msg == WM_KEYDOWN || msg == WM_CHAR) && (wParam == VK_RETURN || wParam == L'\r')) {
        if (msg == WM_KEYDOWN) {
            ApplyScaleEdit();
            g.scaleIgnoreEdit = true;
            PostMessageW(g.hwnd, WM_LEAVE_SCALE, 0, 0);
        }
        return 0;
    }
    if (msg == WM_KEYDOWN && wParam == VK_ESCAPE) {
        g.scaleIgnoreEdit = true;
        ShowScale(true);
        SetFocus(g.hwnd);
        return 0;
    }
    return CallWindowProcW(g.scaleEditProc, hwnd, msg, wParam, lParam);
}

bool PickSvg(HWND hwnd) {
    wchar_t path[MAX_PATH] = {};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"SVG drawings\0*.svg\0All files\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    ofn.lpstrTitle = L"Open SVG";
    ofn.lpstrDefExt = L"svg";
    if (!GetOpenFileNameW(&ofn)) {
        return false;
    }
    g.svgFile = path;
    return true;
}

void UpdateSendButton() {
    const bool ready = g.connected && !g.sending && !g.trace.strokes.empty();
    EnableWindow(g.uploadBtn, ready ? TRUE : FALSE);
    EnableWindow(g.cancelBtn, g.sending ? TRUE : FALSE);
}

void SheetPoint(double x, double y, double midX, double midY, double scale, double& outX, double& outY) {
    const double mmX = kA5WidthMm * 0.5 + (x - midX) * scale;
    const double mmYDown = kA5HeightMm * 0.5 + (y - midY) * scale;
    outX = mmX;
    outY = kA5HeightMm - mmYDown;
}

int KeepCode(double x, double y) {
    int code = 0;
    if (x < kSafeLeftMm) code |= 1;
    else if (x > kSafeRightMm) code |= 2;
    if (y < kSafeBottomMm) code |= 4;
    else if (y > kSafeTopMm) code |= 8;
    return code;
}

bool ClipToSheet(double& x0, double& y0, double& x1, double& y1) {
    int c0 = KeepCode(x0, y0);
    int c1 = KeepCode(x1, y1);
    for (int guard = 0; guard < 8; ++guard) {
        if ((c0 | c1) == 0) {
            return true;
        }
        if ((c0 & c1) != 0) {
            return false;
        }
        const int out = c0 != 0 ? c0 : c1;
        double x = 0;
        double y = 0;
        if (out & 8) {
            x = x0 + (x1 - x0) * (kSafeTopMm - y0) / (y1 - y0);
            y = kSafeTopMm;
        } else if (out & 4) {
            x = x0 + (x1 - x0) * (kSafeBottomMm - y0) / (y1 - y0);
            y = kSafeBottomMm;
        } else if (out & 2) {
            y = y0 + (y1 - y0) * (kSafeRightMm - x0) / (x1 - x0);
            x = kSafeRightMm;
        } else {
            y = y0 + (y1 - y0) * (kSafeLeftMm - x0) / (x1 - x0);
            x = kSafeLeftMm;
        }
        if (out == c0) {
            x0 = x;
            y0 = y;
            c0 = KeepCode(x0, y0);
        } else {
            x1 = x;
            y1 = y;
            c1 = KeepCode(x1, y1);
        }
    }
    return (c0 | c1) == 0;
}

std::string BuildGcode() {
    double minX = 0, minY = 0, maxX = 0, maxY = 0;
    bool any = false;
    for (const SvgStroke& stroke : g.trace.strokes) {
        for (const SvgPoint& point : stroke.points) {
            if (!any) {
                minX = maxX = point.x;
                minY = maxY = point.y;
                any = true;
            } else {
                if (point.x < minX) minX = point.x;
                if (point.y < minY) minY = point.y;
                if (point.x > maxX) maxX = point.x;
                if (point.y > maxY) maxY = point.y;
            }
        }
    }
    if (!any) {
        return {};
    }
    const double midX = (minX + maxX) * 0.5;
    const double midY = (minY + maxY) * 0.5;
    const double scale = g.trace.mmPerUnit * PlotScale();
    std::string gcode;
    gcode += "M0\n";
    gcode += "; M5 raises the pen, M3 lowers it, M2 cancels.\n";
    bool penDown = false;
    bool anyMove = false;
    double curX = 0;
    double curY = 0;
    auto line = [&](const char* word, double x, double y) {
        char text[64];
        snprintf(text, sizeof(text), "%s X%.2f Y%.2f\n", word, x, y);
        gcode += text;
        anyMove = true;
    };
    for (const SvgStroke& stroke : g.trace.strokes) {
        if (stroke.points.size() < 2) {
            continue;
        }
        for (size_t i = 1; i < stroke.points.size(); ++i) {
            double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            SheetPoint(stroke.points[i - 1].x, stroke.points[i - 1].y, midX, midY, scale, x0, y0);
            SheetPoint(stroke.points[i].x, stroke.points[i].y, midX, midY, scale, x1, y1);
            if (!ClipToSheet(x0, y0, x1, y1)) {
                if (penDown) {
                    gcode += "M5\n";
                    penDown = false;
                }
                continue;
            }
            const bool gap = !penDown || std::fabs(x0 - curX) > 0.02 || std::fabs(y0 - curY) > 0.02;
            if (gap) {
                if (penDown) {
                    gcode += "M5\n";
                }
                line("G0", x0, y0);
                gcode += "M3\n";
                penDown = true;
            }
            if (std::fabs(x1 - x0) >= 0.01 || std::fabs(y1 - y0) >= 0.01) {
                line("G1", x1, y1);
            }
            curX = x1;
            curY = y1;
        }
    }
    if (penDown) {
        gcode += "M5\n";
    }
    if (!anyMove) {
        return {};
    }
    return gcode;
}

// How many instructions the robot gets: every G0, G1, M3 and M5 line
int CountInstructions(const std::string& gcode) {
    int count = 0;
    size_t at = 0;
    while (at < gcode.size()) {
        const char first = gcode[at];
        const char second = at + 1 < gcode.size() ? gcode[at + 1] : 0;
        if (first == 'G' || (first == 'M' && (second == '3' || second == '5'))) {
            ++count;
        }
        const size_t end = gcode.find('\n', at);
        if (end == std::string::npos) {
            break;
        }
        at = end + 1;
    }
    return count;
}

void SendPlot() {
    if (!g.connected || g.sending || g.trace.strokes.empty()) {
        return;
    }
    const std::string gcode = BuildGcode();
    if (gcode.empty()) {
        return;
    }
    // The first line is the count, so the robot can show a progress bar
    const std::string packet = "M100 S" + std::to_string(CountInstructions(gcode)) + "\n" + gcode;
    g.sending = true;
    UpdateSendButton();
    BleSendGcode(packet.c_str());
}

void TraceCurrent(HWND hwnd, bool shrinkToPage) {
    if (g.svgFile.empty() && !PickSvg(hwnd)) {
        return;
    }
    std::wstring error;
    SvgTrace next = TraceSvgFile(g.svgFile.c_str(), LodMm(), error);
    if (next.strokes.empty()) {
        MessageBoxW(hwnd, error.empty() ? L"That SVG has no paths to trace." : error.c_str(),
                    L"Open SVG", MB_OK | MB_ICONWARNING);
        return;
    }
    g.trace = std::move(next);
    if (shrinkToPage) {
        const double fit = FitScale(g.trace);
        if (fit < g.plotScale) {
            g.plotScale = fit;
        }
    }
    SyncScaleSlider();
    InvalidateRect(g.canvas, nullptr, FALSE);
    UpdateSendButton();
}

void ApplyBleMessage(const BleMsg* msg) {
    if (!msg || !BleOnMessage(msg->kind, msg->generation)) {
        return;
    }
    const wchar_t* text = msg->text;
    switch (msg->kind) {
    case kBleUiScanning:
    case kBleUiConnecting:
        g.connected = false;
        SetWindowTextW(g.connectBtn, L"Stop");
        break;
    case kBleUiConnected:
        g.connected = true;
        g.sending = false;
        SetWindowTextW(g.connectBtn, L"Disconnect");
        break;
    case kBleUiSending:
        g.sending = true;
        break;
    case kBleUiSent:
    case kBleUiSendFailed:
        g.sending = false;
        break;
    default:
        g.connected = false;
        SetWindowTextW(g.connectBtn, L"Connect");
        break;
    }
    SetWindowTextW(g.bleStatus, text);
    UpdateSendButton();
}

LRESULT CALLBACK CanvasProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;

    case WM_SIZE:
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);

        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HBITMAP old = static_cast<HBITMAP>(SelectObject(mem, bmp));

        {
            Gdiplus::Graphics graphics(mem);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            graphics.Clear(Gdiplus::Color(255, 255, 255));

            if (rc.right > 1 && rc.bottom > 1) {
                double pxPerMm = static_cast<double>(rc.right) / kA5WidthMm;
                const double pyPerMm = static_cast<double>(rc.bottom) / kA5HeightMm;
                if (pyPerMm < pxPerMm) {
                    pxPerMm = pyPerMm;
                }
                const double originX = rc.right * 0.5 - kA5WidthMm * 0.5 * pxPerMm;
                const double originY = rc.bottom * 0.5 - kA5HeightMm * 0.5 * pxPerMm;
                const float safeL = static_cast<float>(originX + kSafeLeftMm * pxPerMm);
                const float safeT = static_cast<float>(originY + kKeepEndMm * pxPerMm);
                const float safeR = static_cast<float>(originX + kSafeRightMm * pxPerMm);
                const float safeB = static_cast<float>(originY + (kA5HeightMm - kKeepEndMm) * pxPerMm);
                const float pageL = static_cast<float>(originX);
                const float pageT = static_cast<float>(originY);
                const float pageW = static_cast<float>(kA5WidthMm * pxPerMm);
                const float pageH = static_cast<float>(kA5HeightMm * pxPerMm);
                const Gdiplus::Color keepRed(255, 200, 24, 24);
                Gdiplus::Region band(Gdiplus::RectF(pageL, pageT, pageW, pageH));
                band.Exclude(Gdiplus::RectF(safeL, safeT, safeR - safeL, safeB - safeT));
                graphics.SetClip(&band);
                const double ang = 15.0 * 3.14159265358979323846 / 180.0;
                const double dx = std::cos(ang);
                const double dy = -std::sin(ang);
                const double nx = -dy;
                const double ny = dx;
                const float corners[4][2] = {
                    {pageL, pageT},
                    {pageL + pageW, pageT},
                    {pageL, pageT + pageH},
                    {pageL + pageW, pageT + pageH},
                };
                double minP = 0;
                double maxP = 0;
                for (int i = 0; i < 4; ++i) {
                    const double p = corners[i][0] * nx + corners[i][1] * ny;
                    if (i == 0 || p < minP) minP = p;
                    if (i == 0 || p > maxP) maxP = p;
                }
                const double gap = 2.6 * pxPerMm;
                Gdiplus::Pen hatch(keepRed, static_cast<Gdiplus::REAL>(std::max(1.0, 0.35 * pxPerMm)));
                const double reach = static_cast<double>(pageW) + pageH;
                for (double p = minP; p <= maxP + gap; p += gap) {
                    const double cx = nx * p;
                    const double cy = ny * p;
                    graphics.DrawLine(
                        &hatch,
                        static_cast<Gdiplus::REAL>(cx - dx * reach),
                        static_cast<Gdiplus::REAL>(cy - dy * reach),
                        static_cast<Gdiplus::REAL>(cx + dx * reach),
                        static_cast<Gdiplus::REAL>(cy + dy * reach));
                }
                graphics.ResetClip();
                Gdiplus::Pen border(keepRed, static_cast<Gdiplus::REAL>(std::max(1.5, 0.4 * pxPerMm)));
                graphics.DrawRectangle(&border, pageL, pageT, pageW, pageH);
                graphics.DrawRectangle(&border, safeL, safeT, safeR - safeL, safeB - safeT);

                const float bandH = safeT - pageT;
                const float labelPx = std::max(8.0f, bandH * 0.62f);
                Gdiplus::FontFamily family(L"Arial");
                Gdiplus::SolidBrush labelBrush(keepRed);
                Gdiplus::Pen labelOutline(Gdiplus::Color(255, 255, 255), 6.0f);
                labelOutline.SetLineJoin(Gdiplus::LineJoinRound);
                Gdiplus::StringFormat labelFormat;
                labelFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
                labelFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                labelFormat.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                const Gdiplus::RectF bands[2] = {
                    Gdiplus::RectF(pageL, pageT, pageW, bandH),
                    Gdiplus::RectF(pageL, safeB, pageW, pageT + pageH - safeB),
                };
                for (const Gdiplus::RectF& area : bands) {
                    Gdiplus::GraphicsPath letters;
                    letters.AddString(L"KEEP OUT", -1, &family, Gdiplus::FontStyleBold, labelPx, area, &labelFormat);
                    graphics.DrawPath(&labelOutline, &letters);
                    graphics.FillPath(&labelBrush, &letters);
                }

                if (!g.trace.strokes.empty()) {
                    const double unit = g.trace.mmPerUnit * PlotScale() * pxPerMm;
                    double minX = 0, minY = 0, maxX = 0, maxY = 0;
                    bool any = false;
                    for (const SvgStroke& stroke : g.trace.strokes) {
                        for (const SvgPoint& point : stroke.points) {
                            if (!any) {
                                minX = maxX = point.x;
                                minY = maxY = point.y;
                                any = true;
                            } else {
                                if (point.x < minX) minX = point.x;
                                if (point.y < minY) minY = point.y;
                                if (point.x > maxX) maxX = point.x;
                                if (point.y > maxY) maxY = point.y;
                            }
                        }
                    }
                    const double midX = (minX + maxX) * 0.5;
                    const double midY = (minY + maxY) * 0.5;
                    const double pageX = rc.right * 0.5;
                    const double pageY = rc.bottom * 0.5;
                    graphics.SetClip(Gdiplus::RectF(safeL, safeT, safeR - safeL, safeB - safeT));
                    Gdiplus::Pen pen(Gdiplus::Color(255, 20, 20, 20), static_cast<Gdiplus::REAL>(1.6 * g.dpi / 96.0));
                    pen.SetStartCap(Gdiplus::LineCapRound);
                    pen.SetEndCap(Gdiplus::LineCapRound);
                    pen.SetLineJoin(Gdiplus::LineJoinRound);
                    for (const SvgStroke& stroke : g.trace.strokes) {
                        if (stroke.points.size() < 2) {
                            continue;
                        }
                        std::vector<Gdiplus::PointF> points;
                        points.reserve(stroke.points.size());
                        for (const SvgPoint& point : stroke.points) {
                            points.push_back(Gdiplus::PointF(
                                static_cast<Gdiplus::REAL>(pageX + (point.x - midX) * unit),
                                static_cast<Gdiplus::REAL>(pageY + (point.y - midY) * unit)));
                        }
                        graphics.DrawLines(&pen, points.data(), static_cast<INT>(points.size()));
                    }
                }
            }
        }

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void CreateControls(HWND hwnd) {
    const DWORD buttonStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS | BS_PUSHBUTTON;

    g.connectBtn = CreateWindowExW(
        0, L"BUTTON", L"Connect", buttonStyle,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CONNECT)),
        g.hinst, nullptr);

    g.bleStatus = CreateWindowExW(
        0, L"STATIC", L"",
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | SS_LEFT | SS_EDITCONTROL,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BLE_STATUS)),
        g.hinst, nullptr);

    g.fileBtn = CreateWindowExW(
        0, L"BUTTON", L"Open SVG", buttonStyle,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_UPLOAD_FILE)),
        g.hinst, nullptr);

    g.lodLabel = CreateWindowExW(
        0, L"STATIC", L"LOD",
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | SS_LEFT | SS_CENTERIMAGE,
        0, 0, 0, 0, hwnd, nullptr, g.hinst, nullptr);

    g.lodSlider = CreateWindowExW(
        0, TRACKBAR_CLASSW, L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS | TBS_HORZ,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LOD)),
        g.hinst, nullptr);
    SendMessageW(g.lodSlider, TBM_SETRANGE, TRUE, MAKELPARAM(0, kLodMax));
    SendMessageW(g.lodSlider, TBM_SETLINESIZE, 0, 8);
    SendMessageW(g.lodSlider, TBM_SETPAGESIZE, 0, 40);
    SendMessageW(g.lodSlider, TBM_SETPOS, TRUE, kLodMax);
    ShowLod();

    g.scaleLabel = CreateWindowExW(
        0, L"STATIC", L"Scale",
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | SS_LEFT | SS_CENTERIMAGE,
        0, 0, 0, 0, hwnd, nullptr, g.hinst, nullptr);
    g.scaleEdit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS | ES_AUTOHSCROLL | ES_RIGHT,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SCALE_PCT)),
        g.hinst, nullptr);
    g.scaleEditProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
        g.scaleEdit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ScaleEditProc)));
    g.scaleUnit = CreateWindowExW(
        0, L"STATIC", L"%",
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | SS_LEFT | SS_CENTERIMAGE,
        0, 0, 0, 0, hwnd, nullptr, g.hinst, nullptr);

    g.scaleSlider = CreateWindowExW(
        0, TRACKBAR_CLASSW, L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS | TBS_HORZ,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SCALE)),
        g.hinst, nullptr);
    SendMessageW(g.scaleSlider, TBM_SETRANGE, TRUE, MAKELPARAM(0, kScaleSliderMax));
    SendMessageW(g.scaleSlider, TBM_SETLINESIZE, 0, 8);
    SendMessageW(g.scaleSlider, TBM_SETPAGESIZE, 0, 40);
    SyncScaleSlider();

    g.uploadBtn = CreateWindowExW(
        0, L"BUTTON", L"Send to Plotter", buttonStyle | WS_DISABLED,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_UPLOAD)),
        g.hinst, nullptr);
    g.cancelBtn = CreateWindowExW(
        0, L"BUTTON", L"Cancel", buttonStyle | WS_DISABLED,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CANCEL)),
        g.hinst, nullptr);
    UpdateSendButton();

    ApplyFont();
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g.hwnd = hwnd;
        g.dpi = GetDpiForWindow(hwnd);
        MakeFont();
        g.canvas = CreateWindowExW(
            WS_EX_CLIENTEDGE, L"RobotCanvas", nullptr,
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
            0, 0, 0, 0, hwnd, nullptr, g.hinst, nullptr);
        CreateControls(hwnd);
        return 0;

    case WM_SIZE:
        Layout(hwnd);
        return 0;

    case WM_DPICHANGED: {
        g.dpi = HIWORD(wParam);
        MakeFont();
        ApplyFont();
        const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
        SetWindowPos(
            hwnd, nullptr, suggested->left, suggested->top,
            suggested->right - suggested->left, suggested->bottom - suggested->top,
            SWP_NOZORDER | SWP_NOACTIVATE);
        Layout(hwnd);
        return 0;
    }

    case WM_LEAVE_SCALE:
        SendMessageW(hwnd, WM_NEXTDLGCTL, reinterpret_cast<WPARAM>(g.canvas), TRUE);
        if (GetFocus() == g.scaleEdit) {
            SetFocus(g.canvas);
        }
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDC_CONNECT:
            BleConnectClicked(hwnd);
            return 0;
        case IDC_UPLOAD_FILE:
            if (PickSvg(hwnd)) {
                TraceCurrent(hwnd, true);
            }
            return 0;
        case IDC_UPLOAD:
            SendPlot();
            return 0;
        case IDC_CANCEL:
            BleCancelPlot();
            return 0;
        case IDC_SCALE_PCT:
            if (HIWORD(wParam) == EN_KILLFOCUS) {
                if (g.scaleIgnoreEdit) {
                    g.scaleIgnoreEdit = false;
                } else {
                    ApplyScaleEdit();
                }
            }
            return 0;
        }
        break;

    case WM_HSCROLL:
        if (reinterpret_cast<HWND>(lParam) == g.lodSlider) {
            ShowLod();
            if (LOWORD(wParam) != TB_THUMBTRACK && !g.svgFile.empty()) {
                TraceCurrent(hwnd, false);
            }
            return 0;
        }
        if (reinterpret_cast<HWND>(lParam) == g.scaleSlider) {
            const double floor = ScaleFloor();
            const double t = static_cast<double>(ScaleSliderPos()) / static_cast<double>(kScaleSliderMax);
            g.plotScale = floor * std::pow(kScaleMax / floor, t);
            ShowScale();
            InvalidateRect(g.canvas, nullptr, FALSE);
            return 0;
        }
        break;

    case WM_BLE: {
        BleMsg* msg = reinterpret_cast<BleMsg*>(lParam);
        ApplyBleMessage(msg);
        delete msg;
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        HWND child = reinterpret_cast<HWND>(lParam);
        wchar_t cls[16] = {};
        GetClassNameW(child, cls, 16);
        if (lstrcmpiW(cls, L"Static") != 0) {
            break;
        }
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
        SetBkMode(hdc, TRANSPARENT);
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
    }

    case WM_GETMINMAXINFO: {
        MINMAXINFO* info = reinterpret_cast<MINMAXINFO*>(lParam);
        info->ptMinTrackSize.x = Scale(760);
        info->ptMinTrackSize.y = Scale(520);
        return 0;
    }

    case WM_DESTROY:
        BleShutdown();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    g.hinst = hInstance;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_BAR_CLASSES;
    InitCommonControlsEx(&icc);

    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&g.gdiToken, &input, nullptr) != Gdiplus::Ok) {
        MessageBoxW(nullptr, L"GDI+ failed to start.", L"Drawing Robot", MB_OK | MB_ICONERROR);
        return 1;
    }

    WNDCLASSEXW canvasClass{};
    canvasClass.cbSize = sizeof(canvasClass);
    canvasClass.lpfnWndProc = CanvasProc;
    canvasClass.hInstance = hInstance;
    canvasClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    canvasClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
    canvasClass.lpszClassName = L"RobotCanvas";
    RegisterClassExW(&canvasClass);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_BTNFACE + 1));
    wc.lpszClassName = L"TomsDrawingRobotHost";
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hIconSm = wc.hIcon;
    RegisterClassExW(&wc);

    HDC screen = GetDC(nullptr);
    g.dpi = static_cast<UINT>(GetDeviceCaps(screen, LOGPIXELSX));
    ReleaseDC(nullptr, screen);

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int width = Scale(1040);
    int height = Scale(680);
    const int workW = work.right - work.left;
    const int workH = work.bottom - work.top;
    if (width > workW) {
        width = workW;
    }
    if (height > workH) {
        height = workH;
    }
    const int x = work.left + (workW - width) / 2;
    const int y = work.top + (workH - height) / 2;

    HWND hwnd = CreateWindowExW(
        0, L"TomsDrawingRobotHost", L"Tom's Terrific Drawing Robot",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        x, y, width, height, nullptr, nullptr, hInstance, nullptr);
    if (!hwnd) {
        Gdiplus::GdiplusShutdown(g.gdiToken);
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (g.font) {
        DeleteObject(g.font);
        g.font = nullptr;
    }
    Gdiplus::GdiplusShutdown(g.gdiToken);
    return static_cast<int>(msg.wParam);
}
