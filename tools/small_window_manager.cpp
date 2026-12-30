// The least a window manager must do for a program to fill the screen: it gives a new window the keyboard, and
// makes a window as large as the screen, and back, when the window asks for it. tools/compare_screens.py starts
// it for the steps files with a "# desktop:" line, because Xvfb has no window manager.
//
//     g++ -std=c++23 -o small_window_manager tools/small_window_manager.cpp -lX11

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <cstdio>
#include <map>

int main()
{
    Display* display = XOpenDisplay(nullptr);
    if (display == nullptr) return 1;
    XSetErrorHandler([](Display*, XErrorEvent*) { return 0; });
    const Window root = DefaultRootWindow(display);
    const int width = DisplayWidth(display, 0), height = DisplayHeight(display, 0);
    const auto atom = [&](const char* name) { return XInternAtom(display, name, False); };
    const Atom state = atom("_NET_WM_STATE"), full = atom("_NET_WM_STATE_FULLSCREEN");
    const auto set = [&](Window window, const char* name, Atom type, const void* value, int count)
    { XChangeProperty(display, window, atom(name), type, 32, PropModeReplace, static_cast<const unsigned char*>(value), count); };
    const Window own = XCreateSimpleWindow(display, root, -10, -10, 1, 1, 0, 0, 0);
    for (const Window window : {root, own}) set(window, "_NET_SUPPORTING_WM_CHECK", XA_WINDOW, &own, 1);
    XChangeProperty(display, own, atom("_NET_WM_NAME"), atom("UTF8_STRING"), 8, PropModeReplace,
                    reinterpret_cast<const unsigned char*>("small"), 5);
    const Atom known[] = {state, full, atom("_NET_ACTIVE_WINDOW")};
    set(root, "_NET_SUPPORTED", XA_ATOM, known, 3);
    XSelectInput(display, root, SubstructureRedirectMask | SubstructureNotifyMask);
    std::map<Window, XWindowAttributes> before;
    for (;;)
    {
        XEvent event;
        XNextEvent(display, &event);
        if (event.type == MapRequest)
        {
            const Window window = event.xmaprequest.window;
            const long normal[] = {NormalState, 0};
            set(window, "WM_STATE", atom("WM_STATE"), normal, 2);
            XMapRaised(display, window);
            XSync(display, False);
            XSetInputFocus(display, window, RevertToParent, CurrentTime);
            set(root, "_NET_ACTIVE_WINDOW", XA_WINDOW, &window, 1);
        }
        else if (event.type == ConfigureRequest)
        {
            const auto& ask = event.xconfigurerequest;
            XWindowChanges to{ask.x, ask.y, ask.width, ask.height, ask.border_width, ask.above, ask.detail};
            if (!before.contains(ask.window)) XConfigureWindow(display, ask.window, static_cast<unsigned>(ask.value_mask), &to);
        }
        else if (event.type == ClientMessage && event.xclient.message_type == state &&
                 (static_cast<Atom>(event.xclient.data.l[1]) == full || static_cast<Atom>(event.xclient.data.l[2]) == full))
        {
            const Window window = event.xclient.window;
            const bool isFull = before.contains(window);
            const bool want = event.xclient.data.l[0] == 1 || (event.xclient.data.l[0] == 2 && !isFull);
            if (want == isFull) continue;
            if (want)
            {
                XGetWindowAttributes(display, window, &before[window]);
                set(window, "_NET_WM_STATE", XA_ATOM, &full, 1);
                XMoveResizeWindow(display, window, 0, 0, static_cast<unsigned>(width), static_cast<unsigned>(height));
            }
            else
            {
                const XWindowAttributes old = before[window];
                before.erase(window);
                set(window, "_NET_WM_STATE", XA_ATOM, &full, 0);
                XMoveResizeWindow(display, window, old.x, old.y, static_cast<unsigned>(old.width), static_cast<unsigned>(old.height));
            }
            std::printf("%s\n", want ? "whole screen" : "window");
            std::fflush(stdout);
        }
        else if (event.type == DestroyNotify) before.erase(event.xdestroywindow.window);
    }
}
