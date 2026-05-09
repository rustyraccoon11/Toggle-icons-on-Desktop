// ==WindhawkMod==
// @id             desktop-icon-toggle
// @name           Desktop Icon Toggle
// @description    Double-click empty desktop space to toggle desktop icons
// @version        2.1
// @author         You
// @include        explorer.exe
// @compilerOptions -luser32 -lcomctl32
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Desktop Icon Toggle
Double-click on any empty area of the desktop to hide or show all desktop icons.
Similar to the feature found in Stardock Fences.

- Only triggers on empty space — double-clicking an icon still opens it normally.
- Works by sending the shell's internal "toggle desktop icons" command.
*/
// ==/WindhawkModReadme==

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <windhawk_utils.h>

// ---------------------------------------------------------------------------
// Globals
// ---------------------------------------------------------------------------
static HWND g_hWndDesktopListView = NULL;  // SysListView32
static HWND g_hWndDefView = NULL;          // SHELLDLL_DefView (parent)
static BOOL g_bListViewSubclassed = FALSE;
static BOOL g_bDefViewSubclassed = FALSE;

// ---------------------------------------------------------------------------
// Find SHELLDLL_DefView (the parent of SysListView32 on the desktop)
// ---------------------------------------------------------------------------
static HWND FindDefViewWindow()
{
    // First try under Progman
    HWND hProgman = FindWindowW(L"Progman", L"Program Manager");
    if (hProgman)
    {
        HWND hDefView = FindWindowExW(hProgman, NULL, L"SHELLDLL_DefView", NULL);
        if (hDefView)
            return hDefView;
    }

    // If not under Progman, enumerate WorkerW windows
    HWND hWorkerW = NULL;
    while ((hWorkerW = FindWindowExW(NULL, hWorkerW, L"WorkerW", NULL)) != NULL)
    {
        HWND hDefView = FindWindowExW(hWorkerW, NULL, L"SHELLDLL_DefView", NULL);
        if (hDefView)
            return hDefView;
    }

    return NULL;
}

// ---------------------------------------------------------------------------
// Find the desktop's SysListView32
// ---------------------------------------------------------------------------
static HWND FindDesktopListView()
{
    HWND hDefView = FindDefViewWindow();
    if (!hDefView)
        return NULL;

    HWND hListView = FindWindowExW(hDefView, NULL, L"SysListView32", NULL);
    if (hListView)
    {
        DWORD dwPid = 0;
        GetWindowThreadProcessId(hListView, &dwPid);
        if (dwPid == GetCurrentProcessId())
            return hListView;
    }

    return NULL;
}

// ---------------------------------------------------------------------------
// Toggle helper — sends the shell command to SHELLDLL_DefView
// ---------------------------------------------------------------------------
static void ToggleDesktopIcons()
{
    HWND hDefView = g_hWndDefView;
    if (!hDefView)
        hDefView = FindDefViewWindow();

    if (hDefView)
    {
        // 0x7402 is the internal shell command for "Show desktop icons"
        // (same as right-click desktop > View > Show desktop icons)
        PostMessageW(hDefView, WM_COMMAND, 0x7402, 0);
        Wh_Log(L"Desktop icons toggled.");
    }
}

// ---------------------------------------------------------------------------
// Subclass for SysListView32 — handles double-click when icons are VISIBLE
// ---------------------------------------------------------------------------
static LRESULT CALLBACK ListViewSubclassProc(
    HWND      hWnd,
    UINT      uMsg,
    WPARAM    wParam,
    LPARAM    lParam,
    DWORD_PTR dwRefData)
{
    if (uMsg == WM_LBUTTONDBLCLK)
    {
        // Hit-test: only toggle if double-click was on empty space, not an icon
        LVHITTESTINFO hitInfo = {};
        hitInfo.pt.x = GET_X_LPARAM(lParam);
        hitInfo.pt.y = GET_Y_LPARAM(lParam);

        int index = ListView_HitTest(hWnd, &hitInfo);

        if (index == -1)
        {
            ToggleDesktopIcons();
            return 0;  // consume the message
        }
    }

    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

// ---------------------------------------------------------------------------
// Subclass for SHELLDLL_DefView — handles double-click when icons are HIDDEN
//
// When icons are hidden, SysListView32 is hidden (SW_HIDE) and doesn't
// receive mouse messages. Clicks fall through to DefView instead.
// We manually detect double-clicks via WM_LBUTTONDOWN timing since
// DefView's window class may not have the CS_DBLCLKS style.
// ---------------------------------------------------------------------------
static DWORD64 s_lastDefViewClickTime = 0;
static POINT   s_lastDefViewClickPos = {0, 0};

static LRESULT CALLBACK DefViewSubclassProc(
    HWND      hWnd,
    UINT      uMsg,
    WPARAM    wParam,
    LPARAM    lParam,
    DWORD_PTR dwRefData)
{
    // Handle native WM_LBUTTONDBLCLK if the class happens to have CS_DBLCLKS
    if (uMsg == WM_LBUTTONDBLCLK)
    {
        // Only toggle if the SysListView32 is currently hidden (icons are off)
        if (g_hWndDesktopListView && !IsWindowVisible(g_hWndDesktopListView))
        {
            ToggleDesktopIcons();
            return 0;
        }
    }

    // Manual double-click detection via WM_LBUTTONDOWN for classes without CS_DBLCLKS
    if (uMsg == WM_LBUTTONDOWN)
    {
        // Only act when icons are hidden (SysListView32 not visible)
        if (g_hWndDesktopListView && !IsWindowVisible(g_hWndDesktopListView))
        {
            DWORD64 now = GetTickCount64();
            DWORD dblClickTime = GetDoubleClickTime();
            int cxDbl = GetSystemMetrics(SM_CXDOUBLECLK);
            int cyDbl = GetSystemMetrics(SM_CYDOUBLECLK);

            int x = GET_X_LPARAM(lParam);
            int y = GET_Y_LPARAM(lParam);

            if ((now - s_lastDefViewClickTime) <= dblClickTime &&
                abs(x - (int)s_lastDefViewClickPos.x) <= cxDbl &&
                abs(y - (int)s_lastDefViewClickPos.y) <= cyDbl)
            {
                // Second click within threshold — it's a double-click
                ToggleDesktopIcons();
                s_lastDefViewClickTime = 0;  // reset so a 3rd click doesn't re-trigger
                return 0;
            }

            s_lastDefViewClickTime = now;
            s_lastDefViewClickPos.x = x;
            s_lastDefViewClickPos.y = y;
        }
    }

    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

// ---------------------------------------------------------------------------
// Apply subclasses to both windows
// ---------------------------------------------------------------------------
static void SubclassDesktop()
{
    if (g_hWndDesktopListView && !g_bListViewSubclassed)
    {
        g_bListViewSubclassed = WindhawkUtils::SetWindowSubclassFromAnyThread(
            g_hWndDesktopListView, ListViewSubclassProc, 0);

        if (g_bListViewSubclassed)
            Wh_Log(L"SysListView32 subclassed.");
        else
            Wh_Log(L"Failed to subclass SysListView32.");
    }

    if (g_hWndDefView && !g_bDefViewSubclassed)
    {
        // Add CS_DBLCLKS so DefView can natively receive WM_LBUTTONDBLCLK
        DWORD_PTR style = GetClassLongPtrW(g_hWndDefView, GCL_STYLE);
        SetClassLongPtrW(g_hWndDefView, GCL_STYLE, style | CS_DBLCLKS);

        g_bDefViewSubclassed = WindhawkUtils::SetWindowSubclassFromAnyThread(
            g_hWndDefView, DefViewSubclassProc, 0);

        if (g_bDefViewSubclassed)
            Wh_Log(L"SHELLDLL_DefView subclassed.");
        else
            Wh_Log(L"Failed to subclass SHELLDLL_DefView.");
    }
}

// ---------------------------------------------------------------------------
// Hook CreateWindowExW to detect desktop windows at creation time
// ---------------------------------------------------------------------------
static bool IsTextualClassName(LPCWSTR lpClassName)
{
    return lpClassName != NULL && ((ULONG_PTR)lpClassName & ~(ULONG_PTR)0xffff) != 0;
}

using CreateWindowExW_t = decltype(&CreateWindowExW);
CreateWindowExW_t CreateWindowExW_orig;

HWND WINAPI CreateWindowExW_hook(
    DWORD     dwExStyle,
    LPCWSTR   lpClassName,
    LPCWSTR   lpWindowName,
    DWORD     dwStyle,
    int       X,
    int       Y,
    int       nWidth,
    int       nHeight,
    HWND      hWndParent,
    HMENU     hMenu,
    HINSTANCE hInstance,
    LPVOID    lpParam)
{
    HWND hRes = CreateWindowExW_orig(
        dwExStyle, lpClassName, lpWindowName,
        dwStyle, X, Y, nWidth, nHeight,
        hWndParent, hMenu, hInstance, lpParam);

    if (g_hWndDesktopListView == NULL
        && hWndParent != NULL
        && lpClassName != NULL
        && IsTextualClassName(lpClassName))
    {
        if (wcscmp(lpClassName, L"SysListView32") == 0)
        {
            WCHAR parentClass[256] = {};
            GetClassNameW(hWndParent, parentClass, ARRAYSIZE(parentClass));

            if (wcscmp(parentClass, L"SHELLDLL_DefView") == 0)
            {
                HWND hRoot = GetAncestor(hWndParent, GA_ROOT);
                WCHAR rootClass[256] = {};
                GetClassNameW(hRoot, rootClass, ARRAYSIZE(rootClass));

                if (wcscmp(rootClass, L"Progman") == 0 ||
                    wcscmp(rootClass, L"WorkerW") == 0)
                {
                    Wh_Log(L"Desktop windows detected via CreateWindowExW hook.");
                    g_hWndDesktopListView = hRes;
                    g_hWndDefView = hWndParent;
                    SubclassDesktop();
                }
            }
        }
    }

    return hRes;
}

// ---------------------------------------------------------------------------
// Windhawk lifecycle
// ---------------------------------------------------------------------------

BOOL Wh_ModInit()
{
    Wh_Log(L"Initializing Desktop Icon Toggle v2.1...");

    Wh_SetFunctionHook(
        (void*)CreateWindowExW,
        (void*)CreateWindowExW_hook,
        (void**)&CreateWindowExW_orig);

    // If explorer is already running, find the windows now
    g_hWndDesktopListView = FindDesktopListView();
    if (g_hWndDesktopListView)
    {
        g_hWndDefView = GetParent(g_hWndDesktopListView);
        Wh_Log(L"Desktop windows found at init.");
        SubclassDesktop();
    }
    else
    {
        Wh_Log(L"Desktop not found yet — waiting for CreateWindowExW hook.");
    }

    return TRUE;
}

void Wh_ModUninit()
{
    if (g_bListViewSubclassed && g_hWndDesktopListView)
    {
        WindhawkUtils::RemoveWindowSubclassFromAnyThread(
            g_hWndDesktopListView, ListViewSubclassProc);
    }

    if (g_bDefViewSubclassed && g_hWndDefView)
    {
        WindhawkUtils::RemoveWindowSubclassFromAnyThread(
            g_hWndDefView, DefViewSubclassProc);
    }

    Wh_Log(L"Desktop Icon Toggle unloaded.");
}