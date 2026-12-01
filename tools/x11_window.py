#!/usr/bin/env python3
"""Find and drive the one application window on a display with no window manager.

  x11_window.py find                          print the id of the mapped window
  x11_window.py resize <window> <w> <h>
  x11_window.py unmap|map|close <window>      close sends WM_DELETE_WINDOW

Used by tools/smoke_game.sh. Talks to libX11 directly, which the engine needs anyway.
"""
import ctypes
import ctypes.util
import sys

x11 = ctypes.CDLL(ctypes.util.find_library("X11") or "libX11.so.6")
Window = ctypes.c_ulong


class ClientMessage(ctypes.Structure):
    _fields_ = [("type", ctypes.c_int), ("serial", ctypes.c_ulong), ("send_event", ctypes.c_int),
                ("display", ctypes.c_void_p), ("window", Window), ("message_type", ctypes.c_ulong),
                ("format", ctypes.c_int), ("data", ctypes.c_long * 5)]


class Event(ctypes.Union):
    _fields_ = [("client", ClientMessage), ("pad", ctypes.c_long * 24)]


class Attributes(ctypes.Structure):
    # XWindowAttributes: only map_state is read.
    _fields_ = [("x", ctypes.c_int), ("y", ctypes.c_int), ("width", ctypes.c_int), ("height", ctypes.c_int),
                ("border_width", ctypes.c_int), ("depth", ctypes.c_int), ("visual", ctypes.c_void_p),
                ("root", Window), ("c_class", ctypes.c_int), ("bit_gravity", ctypes.c_int),
                ("win_gravity", ctypes.c_int), ("backing_store", ctypes.c_int),
                ("backing_planes", ctypes.c_ulong), ("backing_pixel", ctypes.c_ulong),
                ("save_under", ctypes.c_int), ("colormap", ctypes.c_ulong), ("map_installed", ctypes.c_int),
                ("map_state", ctypes.c_int), ("all_event_masks", ctypes.c_long),
                ("your_event_mask", ctypes.c_long), ("do_not_propagate_mask", ctypes.c_long),
                ("override_redirect", ctypes.c_int), ("screen", ctypes.c_void_p)]


CLIENT_MESSAGE = 33
IS_VIEWABLE = 2
x11.XOpenDisplay.restype = ctypes.c_void_p
x11.XDefaultRootWindow.restype = Window
x11.XInternAtom.restype = ctypes.c_ulong
display = x11.XOpenDisplay(None)
if not display:
    sys.exit("cannot open the display")
d = ctypes.c_void_p(display)


def find():
    root, parent, count = Window(), Window(), ctypes.c_uint()
    children = ctypes.POINTER(Window)()
    x11.XQueryTree(d, Window(x11.XDefaultRootWindow(d)), ctypes.byref(root), ctypes.byref(parent),
                   ctypes.byref(children), ctypes.byref(count))
    for i in range(count.value):
        attributes = Attributes()
        if (x11.XGetWindowAttributes(d, Window(children[i]), ctypes.byref(attributes))
                and attributes.map_state == IS_VIEWABLE):
            return children[i]
    return None


command = sys.argv[1]
if command == "find":
    found = find()
    if found is None:
        sys.exit(1)
    print(found)
    sys.exit(0)

window = Window(int(sys.argv[2]))
if command == "resize":
    x11.XResizeWindow(d, window, ctypes.c_uint(int(sys.argv[3])), ctypes.c_uint(int(sys.argv[4])))
elif command == "unmap":
    x11.XUnmapWindow(d, window)
elif command == "map":
    x11.XMapWindow(d, window)
elif command == "close":
    event = Event()
    event.client.type = CLIENT_MESSAGE
    event.client.window = window.value
    event.client.message_type = x11.XInternAtom(d, b"WM_PROTOCOLS", 0)
    event.client.format = 32
    event.client.data[0] = x11.XInternAtom(d, b"WM_DELETE_WINDOW", 0)
    x11.XSendEvent(d, window, 0, ctypes.c_long(0), ctypes.byref(event))
else:
    sys.exit(f"unknown command: {command}")
x11.XSync(d, 0)  # an X error (a window that no longer exists) exits non-zero here
