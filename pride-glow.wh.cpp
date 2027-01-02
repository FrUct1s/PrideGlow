// ==WindhawkMod==
// @id              pride-glow
// @name            Pride Glow
// @description     Rainbow glow around windows, rainbow minimize, maximize and close buttons, and rainbow selection in File Explorer
// @version         2.0.1
// @author          FrUct1s
// @github          https://github.com/FrUct1s
// @include         windhawk.exe
// @include         explorer.exe
// @compilerOptions -ldwmapi -lgdi32 -luser32 -lshell32 -luxtheme -lmsimg32
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Pride Glow
PrideGlow and Pride Selection in one mod.

> **AI ([Copilot](https://ai-declaration.md/)):** Claude writes most of the code, and **[FrUct1s](https://github.com/FrUct1s)** plans, reviews and tests.

- **Windows:** a rainbow glow around the active window, a dull rainbow border around the others, and rainbow
  minimize, maximize and close buttons. This part runs in a windhawk.exe process of its own. It puts click-through
  windows on top of the others and loads nothing into other programs. It rests while a full screen game is in front.
- **File Explorer:** a dull rainbow behind selected lines. Only this part loads into Explorer.

Buttons that look different from the ones of Windows 11 keep their look. Turn the mod off, and everything is as before.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- glow: true
  $name: Glow around the active window
- others: true
  $name: Dull border around the other windows
- buttons: true
  $name: Rainbow minimize, maximize and close buttons
- taskbar: false
  $name: Line on the taskbar
- moving: false
  $name: Moving colors
- selection:
  - enabled: true
    $name: Rainbow behind selected lines
  - fill: 30
    $name: Strength of the background (percent)
  - border: 65
    $name: Strength of the border (percent)
  - hover: true
    $name: Also for the line under the mouse
  $name: File Explorer
*/
// ==/WindhawkModSettings==

#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <string>
#include <vector>

// ===== Part 1: glow, borders and buttons, in a process of its own =====

namespace
{
constexpr UINT ReloadMessage = WM_APP + 1;
constexpr UINT_PTR TickTimer = 1;
constexpr int FrameTime = 66;        // milliseconds between two pictures while the colors move
constexpr int CalmTime = 400;        // the same while nothing moves
constexpr double TurnTime = 14000;   // milliseconds for the colors to go around once

// MappingTheRealm's six Pride colors.
constexpr BYTE Rainbow[6][3] = {{0xFF, 0x70, 0x7C}, {0xFF, 0xA4, 0x52}, {0xFF, 0xDC, 0x61}, {0x52, 0xDB, 0x99}, {0x68, 0xB5, 0xFF}, {0xC2, 0x95, 0xFF}};
constexpr int Steps = 1024;          // how finely the rainbow is divided; a power of two
BYTE palette[Steps][3];             // the bright rainbow
BYTE dullPalette[Steps][3];         // the same, closer to gray

struct Options { bool glow = true, others = true, taskbar = false, moving = false, buttons = true; } options;

/// One of our windows, with its picture. Each pixel has a strength and a place in the rainbow.
struct Strip
{
    HWND window = nullptr;
    HDC memory = nullptr;
    HBITMAP bitmap = nullptr;
    uint32_t* pixels = nullptr;
    int width = 0, height = 0;
    POINT at{};
    bool shown = false;
    std::vector<BYTE> strength;
    std::vector<uint16_t> place;

    bool Resize(int w, int h)
    {
        if (w == width && h == height && pixels) return true;
        if (memory) DeleteDC(memory);
        if (bitmap) DeleteObject(bitmap);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
        void* bits = nullptr;
        memory = CreateCompatibleDC(nullptr);
        bitmap = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        pixels = static_cast<uint32_t*>(bits);
        width = height = 0;
        if (!pixels) return false;
        SelectObject(memory, bitmap);
        width = w; height = h;
        strength.assign(size_t(w) * h, 0);
        place.assign(size_t(w) * h, 0);
        return true;
    }

    void Paint(int phase, const BYTE (*colors)[3] = palette)
    {
        if (!pixels) return;
        for (size_t i = 0; i < strength.size(); i++)
        {
            const unsigned a = strength[i];
            if (!a) { pixels[i] = 0; continue; }
            const BYTE* c = colors[(place[i] + phase) & (Steps - 1)];
            pixels[i] = a << 24 | (c[0] * a / 255) << 16 | (c[1] * a / 255) << 8 | (c[2] * a / 255);
        }
        POINT from{};
        SIZE size{width, height};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(window, nullptr, &at, &size, memory, &from, 0, &blend, ULW_ALPHA);
    }

    void Hide()
    {
        if (shown) ShowWindow(window, SW_HIDE);
        shown = false;
    }
};

enum Kind { Minimize, Maximize, Close };

/// One of the buttons in a title bar: the middle of its icon, counted from the top right corner of the window,
/// and half the size of the icon. All in pixels of the screen; the middle can lie between two of them.
struct Button { Kind kind; float x, y, half; bool restore; };

/// The border around one window, and its buttons.
struct Border
{
    HWND target = nullptr;
    Strip parts[5];                  // above, below, left and right of the window; the last one is for the buttons
    std::vector<Button> buttons;
    ULONGLONG lookAt = 0;            // when to look for the buttons again
    int tries = 0;
    bool zoomed = false, edges = false;
    RECT drawnFor{};
    UINT dpi = 0;
    bool active = false;
    bool seen = false;               // still there at the last look
};

std::vector<Border*> borders;
std::vector<Border*> spare;          // borders of closed windows, used again for the next ones
std::vector<Strip> lines;            // one for each taskbar
HWND helper = nullptr;               // a hidden window that gets the timer and the messages
bool roundCorners = true;
int timerTime = 0;

float Fade(float distance, float width) { return std::exp(-(distance / width) * (distance / width)); }

int Phase() { return options.moving ? Steps - 1 - int(std::fmod(double(GetTickCount64()), TurnTime) / TurnTime * Steps) % Steps : 0; }

HINSTANCE OurModule()
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&OurModule), &module);
    return module;
}

HWND NewStrip()
{
    return CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"PrideGlowStrip", L"", WS_POPUP,
        0, 0, 1, 1, nullptr, nullptr, OurModule(), nullptr);
}

bool IsOurs(HWND window)
{
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process == GetCurrentProcessId();
}

RECT VisibleFrame(HWND window)
{
    RECT frame{};
    // GetWindowRect also counts the invisible part where a window can be resized.
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof frame)) || IsRectEmpty(&frame))
        GetWindowRect(window, &frame);
    return frame;
}

bool IsFullScreen(HWND window)
{
    // A maximized window keeps its title bar; games and videos don't have one.
    if (!window || (GetWindowLongW(window, GWL_STYLE) & WS_CAPTION) == WS_CAPTION) return false;
    wchar_t name[64]{};
    GetClassNameW(window, name, 64);
    for (auto desktop : {L"Progman", L"WorkerW", L"XamlExplorerHostIslandWindow", L"Windows.UI.Core.CoreWindow"})
        if (!wcscmp(name, desktop)) return false;
    MONITORINFO monitor{sizeof monitor};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
    RECT frame{};
    GetWindowRect(window, &frame);
    return frame.left <= monitor.rcMonitor.left && frame.top <= monitor.rcMonitor.top
        && frame.right >= monitor.rcMonitor.right && frame.bottom >= monitor.rcMonitor.bottom;
}

bool CanDecorate(HWND window)
{
    if (!window || !IsWindowVisible(window) || IsIconic(window) || IsOurs(window)) return false;
    if (!(GetWindowLongW(window, GWL_STYLE) & (WS_THICKFRAME | WS_DLGFRAME))) return false;
    if (GetWindowLongW(window, GWL_EXSTYLE) & (WS_EX_TRANSPARENT | WS_EX_NOACTIVATE)) return false;    // overlays
    DWORD cloaked = 0;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
    if (cloaked) return false;
    wchar_t name[64]{};
    GetClassNameW(window, name, 64);
    // The desktop, the taskbars, Start, search, and the pictures of Alt+Tab.
    for (auto skip : {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"XamlExplorerHostIslandWindow", L"Windows.UI.Core.CoreWindow", L"TopLevelWindowForOverflowXamlIsland"})
        if (!wcscmp(name, skip)) return false;
    return !IsFullScreen(window);
}

/// Calculates the border for a window of this size. The formula is the one of BagCheckmarks' glowing
/// border: a thin line on the edge plus a wider light, both fading out softly.
void Build(Border& border, const RECT& frame, float scale)
{
    const int margin = int(std::ceil((border.active ? 26 : 12) * scale)), inside = int(std::ceil(9 * scale));
    const int w = frame.right - frame.left, h = frame.bottom - frame.top;
    const int middle = std::max(h - 2 * inside, 1);
    // For each part: its place relative to the window, and its size.
    const int parts[4][4] = {
        {-margin, -margin, w + 2 * margin, margin + inside}, {-margin, h - inside, w + 2 * margin, margin + inside},
        {-margin, inside, margin + inside, middle}, {w - inside, inside, margin + inside, middle}};
    const float halfW = w / 2.f, halfH = h / 2.f;
    const float corner = roundCorners ? 8 * scale : 0;
    const float thick = border.active ? 1.7f : 1.2f, wide = border.active ? 11.f : 5.f;
    const float lineStrength = border.active ? .95f : .8f, lightStrength = border.active ? .5f : .2f;
    for (int p = 0; p < 4; p++)
    {
        auto& strip = border.parts[p];
        if (!strip.Resize(parts[p][2], parts[p][3])) continue;
        for (int y = 0; y < strip.height; y++)
            for (int x = 0; x < strip.width; x++)
            {
                const float px = parts[p][0] + x + .5f - halfW, py = parts[p][1] + y + .5f - halfH;
                // How far this pixel is from the edge: below 0 is inside, above 0 is outside.
                const float qx = std::abs(px) - (halfW - corner), qy = std::abs(py) - (halfH - corner);
                const float distance = (std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) + std::min(std::max(qx, qy), 0.f) - corner) / scale;
                const float line = Fade(distance, thick);
                const float light = Fade(distance, distance > 0 ? wide : 3.5f);
                const float edge = std::min(line * lineStrength + light * lightStrength, 1.f);
                const size_t i = size_t(y) * strip.width + x;
                strip.strength[i] = BYTE(edge * 255);
                // The rainbow goes once around the window.
                const float turn = std::atan2(py / halfH, px / halfW) / 6.2831853f;
                strip.place[i] = uint16_t(int((turn + 1) * Steps) & (Steps - 1));
            }
    }
}

/// Finds what our strips have to go behind, so that they are directly above a window but below
/// everything that is above it. False if they already are there.
bool FindOrder(HWND window, const Strip* strips, int count, HWND& after)
{
    int found = 0;
    HWND above = GetWindow(window, GW_HWNDPREV);
    for (; above; above = GetWindow(above, GW_HWNDPREV))
    {
        if (std::none_of(strips, strips + count, [above](const Strip& strip) { return strip.window == above; })) break;
        found++;
    }
    after = above ? above : GetWindowLongW(window, GWL_EXSTYLE) & WS_EX_TOPMOST ? HWND_TOPMOST : HWND_TOP;
    return found < count;
}

/// A picture of the top right corner of a window, without anything that lies over the window, so also without our strips.
struct Picture
{
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;
    std::vector<BYTE> drawn;         // is there something other than the background?

    bool Take(HWND window, const RECT& frame, float scale)
    {
        RECT whole{};
        GetWindowRect(window, &whole);
        const int fullWidth = whole.right - whole.left, fullHeight = whole.bottom - whole.top;
        width = std::min<int>(int(200 * scale), frame.right - frame.left);
        height = std::min<int>(int(48 * scale), frame.bottom - frame.top);
        if (width < 20 || height < 16 || fullWidth > 16384 || fullHeight > 16384) return false;
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), fullWidth, -fullHeight, 1, 32, BI_RGB};
        void* bits = nullptr;
        HDC memory = CreateCompatibleDC(nullptr);
        HBITMAP bitmap = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        bool good = false;
        if (bitmap)
        {
            HGDIOBJ before = SelectObject(memory, bitmap);
            good = PrintWindow(window, memory, PW_RENDERFULLCONTENT);
            GdiFlush();
            pixels.resize(size_t(width) * height);
            const int left = frame.right - whole.left - width, top = frame.top - whole.top;
            good = good && left >= 0 && top >= 0 && left + width <= fullWidth && top + height <= fullHeight;
            for (int y = 0; good && y < height; y++)
                std::copy_n(static_cast<uint32_t*>(bits) + size_t(top + y) * fullWidth + left, width, pixels.begin() + size_t(y) * width);
            SelectObject(memory, before);
            DeleteObject(bitmap);
        }
        DeleteDC(memory);
        if (good) FindDrawn(scale);
        return good;
    }

    /// The background of a title bar may change from left to right, so each column is compared with its own middle value.
    void FindDrawn(float scale)
    {
        drawn.assign(pixels.size(), 0);
        const int rows = std::min(int(30 * scale), height);
        std::vector<BYTE> values(rows);
        for (int x = 0; x < width; x++)
        {
            int usual[3];
            for (int c = 0; c < 3; c++)
            {
                for (int y = 0; y < rows; y++) values[y] = BYTE(pixels[size_t(y) * width + x] >> (8 * c));
                std::nth_element(values.begin(), values.begin() + rows / 2, values.end());
                usual[c] = values[rows / 2];
            }
            for (int y = 0; y < height; y++)
            {
                int other = 0;
                for (int c = 0; c < 3; c++) other += std::abs(int(pixels[size_t(y) * width + x] >> (8 * c) & 255) - usual[c]);
                drawn[size_t(y) * width + x] = other > 36;
            }
        }
    }

    bool At(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height && drawn[size_t(y) * width + x]; }
    /// Is something drawn at this place or right next to it?
    bool Near(int x, int y) const { for (int b = -1; b < 2; b++) for (int a = -1; a < 2; a++) if (At(x + a, y + b)) return true; return false; }
};

/// All shapes in the picture that hang together.
std::vector<RECT> FindShapes(const Picture& picture, float scale)
{
    std::vector<RECT> shapes;
    std::vector<BYTE> left = picture.drawn;
    std::vector<POINT> open;
    for (int y = 0; y < picture.height; y++)
        for (int x = 0; x < picture.width; x++)
        {
            if (!left[size_t(y) * picture.width + x]) continue;
            RECT shape{x, y, x + 1, y + 1};
            left[size_t(y) * picture.width + x] = 0;
            open.assign(1, {x, y});
            while (!open.empty())
            {
                const POINT at = open.back();
                open.pop_back();
                shape.left = std::min(shape.left, at.x); shape.right = std::max(shape.right, at.x + 1);
                shape.top = std::min(shape.top, at.y); shape.bottom = std::max(shape.bottom, at.y + 1);
                for (LONG b = std::max(at.y - 1, 0L); b <= std::min<LONG>(at.y + 1, picture.height - 1); b++)
                    for (LONG a = std::max(at.x - 1, 0L); a <= std::min<LONG>(at.x + 1, picture.width - 1); a++)
                        if (auto& here = left[size_t(b) * picture.width + a]) { here = 0; open.push_back({a, b}); }
            }
            shapes.push_back(shape);
        }
    // The two sheets of the restore icon may not touch each other.
    const int gap = std::max(int(2 * scale), 1);
    const LONG most = LONG(16 * scale);
    for (bool again = true; again;)
    {
        again = false;
        for (size_t i = 0; i < shapes.size() && !again; i++)
            for (size_t j = i + 1; j < shapes.size() && !again; j++)
            {
                RECT& a = shapes[i]; const RECT& b = shapes[j];
                const RECT both{std::min(a.left, b.left), std::min(a.top, b.top), std::max(a.right, b.right), std::max(a.bottom, b.bottom)};
                if (a.left > b.right + gap || b.left > a.right + gap || a.top > b.bottom + gap || b.top > a.bottom + gap) continue;
                if (both.right - both.left > most || both.bottom - both.top > most) continue;
                a = both;
                shapes.erase(shapes.begin() + j);
                again = true;
            }
    }
    return shapes;
}

/// Is this shape one of the three icons?
bool IsIcon(const Picture& picture, const RECT& shape, Kind kind, float scale)
{
    const int w = shape.right - shape.left, h = shape.bottom - shape.top;
    if (w < 7 * scale || w > 16 * scale) return false;
    if (kind == Minimize) return h <= std::max(3 * scale, 2.f);
    if (std::abs(w - h) > 2 * scale) return false;
    const int l = shape.left, t = shape.top, r = shape.right - 1, b = shape.bottom - 1, x = (l + r) / 2, y = (t + b) / 2, in = w / 4;
    const bool sides = picture.At(x, t) && picture.At(x, b) && picture.At(l, y) && picture.At(r, y);
    if (kind == Maximize) return sides && !picture.At(x, y);
    return !sides && picture.Near(x, y) && picture.Near(l, t) && picture.Near(r, t) && picture.Near(l, b) && picture.Near(r, b)
        && picture.Near(l + in, t + in) && picture.Near(r - in, t + in) && picture.Near(l + in, b - in) && picture.Near(r - in, b - in)
        && !picture.At(x, t) && !picture.At(x, b) && !picture.At(l, y) && !picture.At(r, y);
}

/// Does Windows itself draw the title bar of this window? Then nothing but its buttons is in their corner.
bool HasWindowsTitleBar(HWND window, const RECT& frame, float scale)
{
    BOOL drawnByWindows = FALSE;
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_NCRENDERING_ENABLED, &drawnByWindows, sizeof drawnByWindows)) || !drawnByWindows) return false;
    POINT inside{};
    ClientToScreen(window, &inside);
    return inside.y - frame.top >= 16 * scale;
}

/// Finds the minimize, maximize and close icons of a window by looking at it. What a window tells about its buttons is no
/// help: Windows 11 draws them 46 pixels wide, but still answers with the places of the older ones, 34 pixels wide, and
/// programs with their own buttons may not answer at all. An icon that isn't found keeps its look.
std::vector<Button> FindButtons(HWND window, const RECT& frame, float scale)
{
    Picture picture;
    if (IsHungAppWindow(window) || !picture.Take(window, frame, scale)) return {};
    const auto shapes = FindShapes(picture, scale);
    const LONG style = GetWindowLongW(window, GWL_STYLE);
    auto button = [&](Kind kind, const RECT& at)
    {
        const int middle = (at.left + at.right) / 2;
        // Inside the restore icon, the edge of the front sheet is close below the top.
        bool restore = false;
        for (int y = at.top + int(std::ceil(1.5f * scale)); kind == Maximize && y < at.top + 4 * scale; y++) restore |= picture.At(middle - 1, y);
        return Button{kind, (at.left + at.right) / 2.f - picture.width, (at.top + at.bottom) / 2.f, (at.right - at.left - 1) / 2.f, restore};
    };
    auto beside = [&](const RECT& from, Kind kind) -> const RECT*
    {
        const RECT* best = nullptr;
        for (const auto& shape : shapes)
        {
            const float apart = (from.left + from.right - shape.left - shape.right) / 2.f, higher = (from.top + from.bottom - shape.top - shape.bottom) / 2.f;
            if (apart < 20 * scale || apart > 100 * scale || std::abs(higher) > (kind == Minimize ? 6 : 2) * scale || !IsIcon(picture, shape, kind, scale)) continue;
            if (!best || shape.left > best->left) best = &shape;
        }
        return best;
    };
    const RECT* close = nullptr;
    for (const auto& shape : shapes)
        if (shape.right > picture.width - 45 * scale && IsIcon(picture, shape, Close, scale) && (!close || shape.right > close->right)) close = &shape;
    if (!close) return {};
    const RECT* maximize = style & (WS_MAXIMIZEBOX | WS_MINIMIZEBOX) ? beside(*close, Maximize) : nullptr;
    const RECT* minimize = style & (WS_MAXIMIZEBOX | WS_MINIMIZEBOX) ? beside(maximize ? *maximize : *close, Minimize) : nullptr;
    // A cross alone may also be something else, such as the one that closes a tab.
    if (!maximize && !minimize && !HasWindowsTitleBar(window, frame, scale))
    {
        DWORD_PTR answer = 0;
        const POINT place{frame.right - picture.width + (close->left + close->right) / 2, frame.top + (close->top + close->bottom) / 2};
        if (!SendMessageTimeoutW(window, WM_NCHITTEST, 0, MAKELPARAM(place.x, place.y), SMTO_ABORTIFHUNG | SMTO_BLOCK, 40, &answer) || answer != HTCLOSE) return {};
    }
    std::vector<Button> buttons{button(Close, *close)};
    if (maximize) buttons.push_back(button(Maximize, *maximize));
    if (minimize) buttons.push_back(button(Minimize, *minimize));
    return buttons;
}

bool Same(const std::vector<Button>& a, const std::vector<Button>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Button& x, const Button& y)
        { return x.kind == y.kind && x.x == y.x && x.y == y.y && x.half == y.half && x.restore == y.restore; });
}

constexpr int Tries = 8;             // how often to look for the buttons of a window

/// How far a place is from the line of an icon. All in pixels at 100 %, counted from the middle of the icon.
float IconDistance(const Button& button, float x, float y, float half)
{
    auto box = [](float px, float py, float half, float corner)
    {
        const float qx = std::abs(px) - (half - corner), qy = std::abs(py) - (half - corner);
        return std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) + std::min(std::max(qx, qy), 0.f) - corner;
    };
    if (button.kind == Minimize) return std::hypot(std::max(std::abs(x) - half, 0.f), y);
    if (button.kind == Close)
    {
        auto diagonal = [half](float along, float beside) { return std::hypot(std::max(std::abs(along) - half * 1.4f, 0.f), beside); };
        const float a = (x + y) * .7071f, b = (x - y) * .7071f;
        return std::min(diagonal(a, b), diagonal(b, a));
    }
    if (!button.restore) return std::abs(box(x, y, half, 1.5f));
    const float front = box(x + 1, y - 1, half - 1, 1.2f), back = box(x - 1, y + 1, half - 1, 1.8f);
    return std::min(std::abs(front), front < 1 ? 99.f : std::abs(back));
}

constexpr int IconRoom = 13;         // from the middle of an icon to the edge of its picture, with the light

RECT ButtonArea(const Border& border, float scale)
{
    const int room = int(std::ceil(IconRoom * scale));
    RECT area{99999, 99999, -99999, -99999};
    for (const auto& button : border.buttons)
    {
        const LONG x = LONG(std::floor(button.x)), y = LONG(std::floor(button.y));
        area.left = std::min(area.left, x - room); area.right = std::max(area.right, x + room + 1);
        area.top = std::min(area.top, y - room); area.bottom = std::max(area.bottom, y + room + 1);
    }
    return area;
}

void BuildButtons(Border& border, float scale)
{
    const RECT area = ButtonArea(border, scale);
    auto& strip = border.parts[4];
    if (!strip.Resize(area.right - area.left, area.bottom - area.top)) return;
    for (int y = 0; y < strip.height; y++)
        for (int x = 0; x < strip.width; x++)
        {
            float strength = 0, turn = 0;
            for (const auto& button : border.buttons)
            {
                const float px = (area.left + x + .5f - button.x) / scale, py = (area.top + y + .5f - button.y) / scale;
                if (std::max(std::abs(px), std::abs(py)) > IconRoom) continue;
                const float distance = IconDistance(button, px, py, button.half / scale);
                const float here = std::min(Fade(distance, 1.05f) + Fade(distance, 3.2f) * (border.active ? .35f : .12f), 1.f);
                if (here > strength) { strength = here; turn = (px + py) / 24 + 1; }
            }
            const size_t i = size_t(y) * strip.width + x;
            strip.strength[i] = BYTE(strength * 255);
            strip.place[i] = uint16_t(int(turn * Steps) & (Steps - 1));
        }
}

void Place(Border& border, const RECT& frame, float scale)
{
    const int margin = int(std::ceil((border.active ? 26 : 12) * scale)), inside = int(std::ceil(9 * scale));
    const RECT area = ButtonArea(border, scale);
    const POINT places[5] = {{frame.left - margin, frame.top - margin}, {frame.left - margin, frame.bottom - inside},
        {frame.left - margin, frame.top + inside}, {frame.right - inside, frame.top + inside}, {frame.right + area.left, frame.top + area.top}};
    HWND after = nullptr;
    const bool reorder = FindOrder(border.target, border.parts, 5, after);
    for (int p = 0; p < 5; p++)
    {
        auto& strip = border.parts[p];
        const bool show = p < 4 ? border.edges : !border.buttons.empty();
        if (!show) strip.Hide();
        if (!reorder && (!show || (strip.shown && strip.at.x == places[p].x && strip.at.y == places[p].y))) continue;
        if (show) strip.at = places[p];
        SetWindowPos(strip.window, after, strip.at.x, strip.at.y, 0, 0,
            SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | (show ? SWP_SHOWWINDOW : 0) | (reorder ? 0 : SWP_NOZORDER));
        strip.shown = show;
    }
}

/// Brings one border up to date: its look, its size and its place.
void Refresh(Border& border, HWND front, bool moveColors, bool mayLook)
{
    const bool active = border.target == front, zoomed = IsZoomed(border.target);
    const bool edges = !zoomed && (active ? options.glow : options.others);
    const RECT frame = VisibleFrame(border.target);
    const UINT dpi = std::max(GetDpiForWindow(border.target), 96u);
    const float scale = dpi / 96.f;
    const bool resized = dpi != border.dpi || frame.right - frame.left != border.drawnFor.right - border.drawnFor.left
        || frame.bottom - frame.top != border.drawnFor.bottom - border.drawnFor.top;
    const bool rebuild = resized || active != border.active || zoomed != border.zoomed || edges != border.edges;
    const ULONGLONG now = GetTickCount64();
    // Maximizing moves the buttons. Otherwise they keep their distance to the right edge, but a program may have moved
    // them, so a window is also looked at again when it comes to the front or has got another size.
    if (dpi != border.dpi || zoomed != border.zoomed) { border.buttons.clear(); border.lookAt = now + 150; border.tries = 0; }
    else if (resized || (active && !border.active)) { border.lookAt = now + 400; border.tries = 0; }
    border.active = active;
    border.zoomed = zoomed;
    border.edges = edges;
    border.dpi = dpi;
    border.drawnFor = frame;

    // The buttons stay where they are at the right edge, so while a window is resized they only move along.
    bool newButtons = false;
    if (!options.buttons) { border.buttons.clear(); border.lookAt = 0; border.tries = 0; }
    else if (mayLook && now >= border.lookAt && border.tries < Tries)
    {
        // Nothing found: the window may still be starting, or the mouse is on a button. Look again a few times, less and less often.
        std::vector<Button> found = FindButtons(border.target, frame, scale);
        border.tries = found.empty() ? border.tries + 1 : Tries;
        border.lookAt = now + 1000 * border.tries;
        if ((!found.empty() || border.tries >= 3) && !Same(found, border.buttons)) { border.buttons = found; newButtons = true; }
    }
    if (edges && rebuild) Build(border, frame, scale);
    if (!border.buttons.empty() && (rebuild || newButtons)) BuildButtons(border, scale);
    Place(border, frame, scale);
    if (!rebuild && !newButtons && !(active && moveColors)) return;
    for (auto& strip : border.parts)
    {
        if (!strip.shown) continue;
        if (active) strip.Paint(Phase()); else strip.Paint(0, dullPalette);
    }
}

void Retire(Border* border)
{
    for (auto& strip : border->parts) strip.Hide();
    border->target = nullptr;
    border->drawnFor = {};
    border->buttons.clear();
    border->lookAt = 0;
    border->tries = 0;
    spare.push_back(border);
}

BOOL CALLBACK CollectWindow(HWND window, LPARAM list)
{
    if (CanDecorate(window)) reinterpret_cast<std::vector<HWND>*>(list)->push_back(window);
    return TRUE;
}

/// Is a full screen game in front of this taskbar? Also true while you work on another screen and the game only stays open.
bool IsCovered(const RECT& bar)
{
    for (int part = 1; part < 4; part++)
    {
        // This finds the window that is really on top there. Our own click-through windows don't count.
        HWND top = WindowFromPoint({bar.left + (bar.right - bar.left) * part / 4, (bar.top + bar.bottom) / 2});
        if (top && IsFullScreen(GetAncestor(top, GA_ROOT))) return true;
    }
    return false;
}

void UpdateLines(HWND fullScreen, bool moveColors)
{
    std::vector<HWND> bars;
    if (options.taskbar)
        for (auto name : {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"})
            for (HWND bar = nullptr; (bar = FindWindowExW(nullptr, bar, name, nullptr));)
                if (IsWindowVisible(bar)) bars.push_back(bar);
    while (lines.size() < bars.size()) { lines.emplace_back(); lines.back().window = NewStrip(); }
    for (size_t i = 0; i < lines.size(); i++)
    {
        auto& line = lines[i];
        if (i >= bars.size()) { line.Hide(); continue; }
        RECT bar{};
        GetWindowRect(bars[i], &bar);
        const HMONITOR screen = MonitorFromWindow(bars[i], MONITOR_DEFAULTTONEAREST);
        MONITORINFO monitor{sizeof monitor};
        GetMonitorInfoW(screen, &monitor);
        const float scale = std::max(GetDpiForWindow(bars[i]), 96u) / 96.f;
        // Not over a game, not for a taskbar that is hidden right now, and not if it stands at another side.
        if ((fullScreen && MonitorFromWindow(fullScreen, MONITOR_DEFAULTTONEAREST) == screen) || IsCovered(bar)
            || monitor.rcMonitor.bottom - bar.top < 12 * scale || bar.top < (monitor.rcMonitor.top + monitor.rcMonitor.bottom) / 2) { line.Hide(); continue; }
        const int up = int(9 * scale), height = up + int(6 * scale), width = bar.right - bar.left;
        const bool resized = line.width != width || line.height != height;
        if (resized && line.Resize(width, height))
            for (int y = 0; y < height; y++)
            {
                const float distance = (y + .5f - up) / scale - 1;
                const float strength = std::min(Fade(distance, 1.3f) + Fade(distance, 4) * .3f, 1.f);
                for (int x = 0; x < width; x++)
                {
                    line.strength[size_t(y) * width + x] = BYTE(strength * 255);
                    line.place[size_t(y) * width + x] = uint16_t(x * (Steps - 1) / width);
                }
            }
        const bool moved = line.at.x != bar.left || line.at.y != bar.top - up;
        line.at = {bar.left, bar.top - up};
        if (resized || moved || !line.shown || moveColors) line.Paint(Phase());
        HWND after = nullptr;
        const bool reorder = FindOrder(bars[i], &line, 1, after);
        if (moved || !line.shown || reorder)
            SetWindowPos(line.window, after, line.at.x, line.at.y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW | (reorder ? 0 : SWP_NOZORDER));
        line.shown = true;
    }
}

/// Puts everything where it belongs. Called for each picture and when windows change.
void Update(bool paint)
{
    HWND front = GetForegroundWindow();
    if (front && !IsOurs(front)) front = GetAncestor(front, GA_ROOT);
    HWND fullScreen = IsFullScreen(front) ? front : nullptr;

    std::vector<HWND> windows;
    if (options.others || options.buttons) EnumWindows(CollectWindow, reinterpret_cast<LPARAM>(&windows));
    else if (options.glow && CanDecorate(front)) windows.push_back(front);

    for (auto* border : borders) border->seen = false;
    for (HWND window : windows)
    {
        auto known = std::find_if(borders.begin(), borders.end(), [window](const Border* border) { return border->target == window; });
        if (known != borders.end()) { (*known)->seen = true; continue; }
        Border* border = nullptr;
        if (!spare.empty()) { border = spare.back(); spare.pop_back(); }
        else
        {
            border = new Border;
            for (auto& strip : border->parts) strip.window = NewStrip();
        }
        border->target = window;
        border->seen = true;
        borders.push_back(border);
    }
    for (auto* border : borders) if (!border->seen) Retire(border);
    borders.erase(std::remove_if(borders.begin(), borders.end(), [](const Border* border) { return !border->seen; }), borders.end());

    // While a game fills the screen, nothing moves.
    const bool moveColors = paint && options.moving && !fullScreen;
    for (auto* border : borders) Refresh(*border, front, moveColors, paint && !fullScreen);
    if (paint) UpdateLines(fullScreen, moveColors);

    const int time = options.moving && !fullScreen ? FrameTime : CalmTime;
    if (time != timerTime) SetTimer(helper, TickTimer, timerTime = time, nullptr);
}

void CALLBACK OnWindowEvent(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG child, DWORD, DWORD)
{
    if (event == EVENT_SYSTEM_FOREGROUND || event == EVENT_SYSTEM_MINIMIZEEND) { Update(false); return; }
    if (object != OBJID_WINDOW || child != 0 || !window) return;
    // A window with a border moved. This comes very often, so do only what is needed.
    for (auto* border : borders)
        if (border->target == window)
        {
            if (!CanDecorate(window)) { Update(false); return; }
            HWND front = GetForegroundWindow();
            Refresh(*border, front ? GetAncestor(front, GA_ROOT) : nullptr, false, false);
            return;
        }
}

void LoadGlowSettings()
{
    options.glow = Wh_GetIntSetting(L"glow");
    options.others = Wh_GetIntSetting(L"others");
    options.buttons = Wh_GetIntSetting(L"buttons");
    options.taskbar = Wh_GetIntSetting(L"taskbar");
    options.moving = Wh_GetIntSetting(L"moving");
}

LRESULT CALLBACK HelperProc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    switch (message)
    {
        case WM_TIMER: Update(true); return 0;
        case ReloadMessage:
            LoadGlowSettings();
            for (auto& line : lines) line.Paint(Phase());
            Update(true);
            return 0;
        case WM_CLOSE: DestroyWindow(window); return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

DWORD WINAPI GlowThread(void* ready)
{
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    for (int i = 0; i < Steps; i++)
    {
        const float t = i * 6.f / Steps;
        const int from = int(t);
        for (int c = 0; c < 3; c++)
            palette[i][c] = BYTE(Rainbow[from][c] + (Rainbow[(from + 1) % 6][c] - Rainbow[from][c]) * (t - from));
        const int gray = (palette[i][0] + palette[i][1] + palette[i][2]) / 3;
        for (int c = 0; c < 3; c++) dullPalette[i][c] = BYTE((palette[i][c] * 6 + gray * 4) / 10 * 85 / 100);
    }
    // Windows 10 has square windows. Its version number is only told truthfully by this function.
    RTL_OSVERSIONINFOW version{sizeof version};
    if (auto tell = reinterpret_cast<LONG(WINAPI*)(RTL_OSVERSIONINFOW*)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll"), "RtlGetVersion"))))
        if (!tell(&version)) roundCorners = version.dwBuildNumber >= 22000;
    WNDCLASSW strip{};
    strip.lpfnWndProc = DefWindowProcW;
    strip.hInstance = OurModule();
    strip.lpszClassName = L"PrideGlowStrip";
    RegisterClassW(&strip);
    WNDCLASSW helperClass{};
    helperClass.lpfnWndProc = HelperProc;
    helperClass.hInstance = OurModule();
    helperClass.lpszClassName = L"PrideGlowHelper";
    RegisterClassW(&helperClass);
    helper = CreateWindowExW(WS_EX_TOOLWINDOW, L"PrideGlowHelper", L"Pride Glow", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, OurModule(), nullptr);
    LoadGlowSettings();
    SetEvent(HANDLE(ready));
    if (!helper) return 1;

    HWINEVENTHOOK hooks[3];
    const DWORD events[3] = {EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_MINIMIZEEND, EVENT_OBJECT_LOCATIONCHANGE};
    for (int i = 0; i < 3; i++) hooks[i] = SetWinEventHook(events[i], events[i], nullptr, OnWindowEvent, 0, 0, WINEVENT_OUTOFCONTEXT);
    Update(true);

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    for (auto hook : hooks) UnhookWinEvent(hook);
    return 0;
}

HANDLE glowThread = nullptr;
}

BOOL WhTool_ModInit()
{
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ready) return FALSE;
    glowThread = CreateThread(nullptr, 0, GlowThread, ready, 0, nullptr);
    if (glowThread) WaitForSingleObject(ready, 5000);
    // If the thread is late, it still needs the event, so that is only closed once it was set.
    if (helper) CloseHandle(ready);
    return glowThread && helper;
}

void WhTool_ModSettingsChanged() { PostMessageW(helper, ReloadMessage, 0, 0); }

void WhTool_ModUninit()
{
    PostMessageW(helper, WM_CLOSE, 0, 0);
    WaitForSingleObject(glowThread, 3000);
}

// ===== Part 2: the selected lines, inside File Explorer =====

namespace
{
struct { bool enabled = true; int fill = 30, border = 65; bool hover = true; } selection;

/// Draws the rainbow plate. The strengths go from 0 to 1. False if that isn't possible; then Windows draws its own.
bool DrawPlate(HDC target, const RECT& rect, const RECT* clip, float fill, float border)
{
    const int width = rect.right - rect.left, height = rect.bottom - rect.top;
    if (width < 3 || height < 3 || int64_t(width) * height > 4000000) return false;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    HDC memory = CreateCompatibleDC(target);
    if (!memory) return false;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap) { DeleteDC(memory); return false; }
    HGDIOBJ before = SelectObject(memory, bitmap);

    auto* pixels = static_cast<uint32_t*>(bits);
    const float scale = std::max(GetDeviceCaps(target, LOGPIXELSX), 96) / 96.f;
    const float corner = std::min(4 * scale, std::min(width, height) / 2.f), line = std::max(1.f, std::round(scale));
    for (int x = 0; x < width; x++)
    {
        const float place = x * 5.f / width;
        const int from = std::min(int(place), 4);
        float color[3];
        for (int c = 0; c < 3; c++) color[c] = Rainbow[from][c] + (Rainbow[from + 1][c] - Rainbow[from][c]) * (place - from);
        for (int y = 0; y < height; y++)
        {
            // How far this pixel is from the edge of the rounded plate: below 0 is inside.
            const float qx = std::abs(x + .5f - width / 2.f) - (width / 2.f - corner), qy = std::abs(y + .5f - height / 2.f) - (height / 2.f - corner);
            const float distance = std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) + std::min(std::max(qx, qy), 0.f) - corner;
            const float inside = std::clamp(.5f - distance, 0.f, 1.f), edge = std::clamp(distance + line + .5f, 0.f, 1.f);
            const float alpha = inside * (fill + (border - fill) * edge);
            pixels[y * width + x] = uint32_t(alpha * 255) << 24 | uint32_t(color[0] * alpha) << 16 | uint32_t(color[1] * alpha) << 8 | uint32_t(color[2] * alpha);
        }
    }

    const int saved = SaveDC(target);
    if (clip) IntersectClipRect(target, clip->left, clip->top, clip->right, clip->bottom);
    const BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    const bool drawn = AlphaBlend(target, rect.left, rect.top, width, height, memory, 0, 0, width, height, blend);
    if (saved) RestoreDC(target, saved);
    SelectObject(memory, before);
    DeleteObject(bitmap);
    DeleteDC(memory);
    return drawn;
}

/// Does this name end with the given class? Themes can have a prefix, such as "Explorer::ListView".
bool IsClass(HTHEME theme, const wchar_t* wanted)
{
    // uxtheme.dll has this function without a name, under number 74.
    using GetThemeClass_t = HRESULT(WINAPI*)(HTHEME, LPWSTR, int);
    static const auto getThemeClass = reinterpret_cast<GetThemeClass_t>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"uxtheme.dll"), MAKEINTRESOURCEA(74))));
    wchar_t name[64]{};
    if (!getThemeClass || FAILED(getThemeClass(theme, name, 64))) return false;
    const int length = lstrlenW(name), tail = lstrlenW(wanted);
    return length >= tail && !lstrcmpiW(name + length - tail, wanted);
}

bool Replace(HTHEME theme, HDC target, int part, int state, const RECT* rect, const RECT* clip)
{
    if (!selection.enabled || !rect || !target || (part != 1 && part != 3)) return false;
    const float fill = selection.fill / 100.f, border = selection.border / 100.f;
    if (part == 3)    // the frame around the line that was clicked last
        return (state == 1 || state == 2) && IsClass(theme, L"ItemsView") && DrawPlate(target, *rect, clip, 0, border);
    if (state != 2 && state != 3 && state != 5 && state != 6) return false;
    if (state == 2 && !selection.hover) return false;
    if (!IsClass(theme, L"ListView") && !IsClass(theme, L"TreeView")) return false;
    switch (state)
    {
        case 2: return DrawPlate(target, *rect, clip, fill * .4f, border * .3f);     // under the mouse
        case 5: return DrawPlate(target, *rect, clip, fill * .65f, border * .55f);   // selected, but another window is active
        case 6: return DrawPlate(target, *rect, clip, fill * 1.25f, border);         // selected and under the mouse
        default: return DrawPlate(target, *rect, clip, fill, border);
    }
}

using DrawThemeBackground_t = decltype(&DrawThemeBackground);
DrawThemeBackground_t DrawThemeBackground_Original;
HRESULT WINAPI DrawThemeBackground_Hook(HTHEME theme, HDC target, int part, int state, LPCRECT rect, LPCRECT clip)
{
    if (Replace(theme, target, part, state, rect, clip)) return S_OK;
    return DrawThemeBackground_Original(theme, target, part, state, rect, clip);
}

using DrawThemeBackgroundEx_t = decltype(&DrawThemeBackgroundEx);
DrawThemeBackgroundEx_t DrawThemeBackgroundEx_Original;
HRESULT WINAPI DrawThemeBackgroundEx_Hook(HTHEME theme, HDC target, int part, int state, LPCRECT rect, const DTBGOPTS* options)
{
    const RECT* clip = options && (options->dwFlags & DTBG_CLIPRECT) ? &options->rcClip : nullptr;
    if (Replace(theme, target, part, state, rect, clip)) return S_OK;
    return DrawThemeBackgroundEx_Original(theme, target, part, state, rect, options);
}

void LoadSelectionSettings()
{
    selection.enabled = Wh_GetIntSetting(L"selection.enabled") != 0;
    selection.fill = std::clamp(Wh_GetIntSetting(L"selection.fill"), 0, 80);
    selection.border = std::clamp(Wh_GetIntSetting(L"selection.border"), 0, 100);
    selection.hover = Wh_GetIntSetting(L"selection.hover") != 0;
}

BOOL InitSelection()
{
    LoadSelectionSettings();
    return Wh_SetFunctionHook(reinterpret_cast<void*>(DrawThemeBackground), reinterpret_cast<void*>(DrawThemeBackground_Hook), reinterpret_cast<void**>(&DrawThemeBackground_Original))
        && Wh_SetFunctionHook(reinterpret_cast<void*>(DrawThemeBackgroundEx), reinterpret_cast<void*>(DrawThemeBackgroundEx_Hook), reinterpret_cast<void**>(&DrawThemeBackgroundEx_Original));
}

/// Is this Explorer? The mod only loads there and into Windhawk's own process.
bool InExplorer()
{
    static const bool explorer = []
    {
        wchar_t path[MAX_PATH]{};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        const wchar_t* name = wcsrchr(path, L'\\');
        return name && !lstrcmpiW(name + 1, L"explorer.exe");
    }();
    return explorer;
}
}

////////////////////////////////////////////////////////////////////////////////
// Windhawk tool mod implementation for mods which don't need to inject to other
// processes or hook other functions. Context:
// https://github.com/ramensoftware/windhawk/wiki/Mods-as-tools:-Running-mods-in-a-dedicated-process
//
// The mod will load and run in a dedicated windhawk.exe process.
//
// Paste the code below as part of the mod code, and use these callbacks:
// * WhTool_ModInit
// * WhTool_ModSettingsChanged
// * WhTool_ModUninit
//
// Currently, other callbacks are not supported.

bool g_isToolModProcessLauncher;
HANDLE g_toolModProcessMutex;

void WINAPI EntryPoint_Hook() {
    Wh_Log(L">");
    ExitThread(0);
}

BOOL Wh_ModInit() {
    if (InExplorer()) return InitSelection();

    DWORD sessionId;
    if (ProcessIdToSessionId(GetCurrentProcessId(), &sessionId) &&
        sessionId == 0) {
        return FALSE;
    }

    bool isExcluded = false;
    bool isToolModProcess = false;
    bool isCurrentToolModProcess = false;
    int argc;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLine(), &argc);
    if (!argv) {
        Wh_Log(L"CommandLineToArgvW failed");
        return FALSE;
    }

    for (int i = 1; i < argc; i++) {
        if (wcscmp(argv[i], L"-service") == 0 ||
            wcscmp(argv[i], L"-service-start") == 0 ||
            wcscmp(argv[i], L"-service-stop") == 0) {
            isExcluded = true;
            break;
        }
    }

    for (int i = 1; i < argc - 1; i++) {
        if (wcscmp(argv[i], L"-tool-mod") == 0) {
            isToolModProcess = true;
            if (wcscmp(argv[i + 1], WH_MOD_ID) == 0) {
                isCurrentToolModProcess = true;
            }
            break;
        }
    }

    LocalFree(argv);

    if (isExcluded) {
        return FALSE;
    }

    if (isCurrentToolModProcess) {
        g_toolModProcessMutex =
            CreateMutex(nullptr, TRUE, L"windhawk-tool-mod_" WH_MOD_ID);
        if (!g_toolModProcessMutex) {
            Wh_Log(L"CreateMutex failed");
            ExitProcess(1);
        }

        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            Wh_Log(L"Tool mod already running (%s)", WH_MOD_ID);
            ExitProcess(1);
        }

        if (!WhTool_ModInit()) {
            ExitProcess(1);
        }

        IMAGE_DOS_HEADER* dosHeader =
            (IMAGE_DOS_HEADER*)GetModuleHandle(nullptr);
        IMAGE_NT_HEADERS* ntHeaders =
            (IMAGE_NT_HEADERS*)((BYTE*)dosHeader + dosHeader->e_lfanew);

        DWORD entryPointRVA = ntHeaders->OptionalHeader.AddressOfEntryPoint;
        void* entryPoint = (BYTE*)dosHeader + entryPointRVA;

        Wh_SetFunctionHook(entryPoint, (void*)EntryPoint_Hook, nullptr);
        return TRUE;
    }

    if (isToolModProcess) {
        return FALSE;
    }

    g_isToolModProcessLauncher = true;
    return TRUE;
}

void Wh_ModAfterInit() {
    if (!g_isToolModProcessLauncher) {
        return;
    }

    WCHAR currentProcessPath[MAX_PATH];
    switch (GetModuleFileName(nullptr, currentProcessPath,
                              ARRAYSIZE(currentProcessPath))) {
        case 0:
        case ARRAYSIZE(currentProcessPath):
            Wh_Log(L"GetModuleFileName failed");
            return;
    }

    WCHAR
    commandLine[MAX_PATH + 2 +
                (sizeof(L" -tool-mod \"" WH_MOD_ID "\"") / sizeof(WCHAR)) - 1];
    swprintf_s(commandLine, L"\"%s\" -tool-mod \"%s\"", currentProcessPath,
               WH_MOD_ID);

    HMODULE kernelModule = GetModuleHandle(L"kernelbase.dll");
    if (!kernelModule) {
        kernelModule = GetModuleHandle(L"kernel32.dll");
        if (!kernelModule) {
            Wh_Log(L"No kernelbase.dll/kernel32.dll");
            return;
        }
    }

    using CreateProcessInternalW_t = BOOL(WINAPI*)(
        HANDLE hUserToken, LPCWSTR lpApplicationName, LPWSTR lpCommandLine,
        LPSECURITY_ATTRIBUTES lpProcessAttributes,
        LPSECURITY_ATTRIBUTES lpThreadAttributes, WINBOOL bInheritHandles,
        DWORD dwCreationFlags, LPVOID lpEnvironment, LPCWSTR lpCurrentDirectory,
        LPSTARTUPINFOW lpStartupInfo,
        LPPROCESS_INFORMATION lpProcessInformation,
        PHANDLE hRestrictedUserToken);
    CreateProcessInternalW_t pCreateProcessInternalW =
        (CreateProcessInternalW_t)GetProcAddress(kernelModule,
                                                 "CreateProcessInternalW");
    if (!pCreateProcessInternalW) {
        Wh_Log(L"No CreateProcessInternalW");
        return;
    }

    STARTUPINFO si{
        .cb = sizeof(STARTUPINFO),
        .dwFlags = STARTF_FORCEOFFFEEDBACK,
    };
    PROCESS_INFORMATION pi;
    if (!pCreateProcessInternalW(nullptr, currentProcessPath, commandLine,
                                 nullptr, nullptr, FALSE, NORMAL_PRIORITY_CLASS,
                                 nullptr, nullptr, &si, &pi, nullptr)) {
        Wh_Log(L"CreateProcess failed");
        return;
    }

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
}

void Wh_ModSettingsChanged() {
    if (InExplorer()) { LoadSelectionSettings(); return; }

    if (g_isToolModProcessLauncher) {
        return;
    }

    WhTool_ModSettingsChanged();
}

void Wh_ModUninit() {
    if (InExplorer()) return;

    if (g_isToolModProcessLauncher) {
        return;
    }

    WhTool_ModUninit();
    ExitProcess(0);
}
