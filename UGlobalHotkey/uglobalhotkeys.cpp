#include <QtCore>
#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <QApplication>
#include <QGuiApplication>
#include <cstdlib>
#endif

#include "hotkeymap.h"
#include "uglobalhotkeys.h"

#if defined(UGLOBALHOTKEY_X11)

// The modifiers that are part of a hotkey. Everything else in an event's state
// is a lock - Caps Lock, Num Lock, Scroll Lock - or a pointer button, none of
// which should keep a hotkey from firing.
static const uint16_t HOTKEY_MODS = XCB_MOD_MASK_SHIFT | XCB_MOD_MASK_CONTROL | XCB_MOD_MASK_1 | XCB_MOD_MASK_4;

// A grab is for one exact modifier state, so each hotkey is grabbed once per
// combination of the locks that may be on.
static const uint16_t LOCK_MODS[] = {
    0,
    XCB_MOD_MASK_LOCK,
    XCB_MOD_MASK_2,
    XCB_MOD_MASK_LOCK | XCB_MOD_MASK_2,
};

// The keycode producing a keysym in the current keyboard mapping, preferring
// the key that produces it unshifted. 0 if there is none.
static xcb_keycode_t KeysymToKeycode(xcb_connection_t* connection, xcb_keysym_t keysym)
{
    const xcb_setup_t* setup = xcb_get_setup(connection);
    xcb_get_keyboard_mapping_reply_t* reply = xcb_get_keyboard_mapping_reply(connection,
        xcb_get_keyboard_mapping(connection, setup->min_keycode, setup->max_keycode - setup->min_keycode + 1), NULL);
    if (!reply) {
        return 0;
    }

    xcb_keycode_t result = 0;
    int perKeycode = reply->keysyms_per_keycode;
    if (perKeycode > 0) {
        xcb_keysym_t* keysyms = xcb_get_keyboard_mapping_keysyms(reply);
        int count = xcb_get_keyboard_mapping_keysyms_length(reply) / perKeycode;
        for (int column = 0; column < perKeycode && !result; column++) {
            for (int i = 0; i < count; i++) {
                if (keysyms[i * perKeycode + column] == keysym) {
                    result = setup->min_keycode + i;
                    break;
                }
            }
        }
    }
    free(reply);
    return result;
}

#endif

UGlobalHotkeys::UGlobalHotkeys(QWidget *parent)
    : QWidget(parent)
{
    #if defined(UGLOBALHOTKEY_X11)
    X11Connection = NULL;
    X11Wid = 0;
    #if QT_VERSION >= QT_VERSION_CHECK(6, 2, 0) && QT_CONFIG(xcb)
    if (auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>()) {
        X11Connection = x11->connection();
    }
    #endif
    if (X11Connection) {
        X11Wid = xcb_setup_roots_iterator(xcb_get_setup(X11Connection)).data->root;
        qApp->installNativeEventFilter(this);
    }
    #endif
}

bool UGlobalHotkeys::isRegistered(size_t id) const
{
    #if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    return Registered.contains(id);
    #else
    return HotkeyRefs.contains(id);
    #endif
}

void UGlobalHotkeys::registerHotkey(const QString& keySeq, size_t id) {
    registerHotkey(UKeySequence(keySeq), id);
}

#if defined(Q_OS_MAC)
OSStatus macHotkeyHandler(EventHandlerCallRef nextHandler, EventRef theEvent, void* userData) {
    Q_UNUSED(nextHandler);
    EventHotKeyID hkCom;
    GetEventParameter(theEvent,kEventParamDirectObject,typeEventHotKeyID,NULL,
        sizeof(hkCom),NULL,&hkCom);
    size_t id = hkCom.id;

    UGlobalHotkeys* caller = (UGlobalHotkeys*)userData;
    caller->onHotkeyPressed(id);
    return noErr;
}
#endif

void UGlobalHotkeys::registerHotkey(const UKeySequence& keySeq, size_t id) {
    if (keySeq.Size() == 0) {
        throw UException("Empty hotkeys");
    }
    #if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    if (Registered.find(id) != Registered.end()) {
        unregisterHotkey(id);
    }
    #endif
    #if defined(Q_OS_WIN)
    size_t winMod = 0;
    size_t key = VK_F2;

    for (size_t i = 0; i != keySeq.Size(); i++) {
        if (keySeq[i] == Qt::Key_Control) {
            winMod |= MOD_CONTROL;
        } else if (keySeq[i] == Qt::Key_Alt) {
            winMod |= MOD_ALT;
        } else if (keySeq[i] == Qt::Key_Shift) {
            winMod |= MOD_SHIFT;
        } else if (keySeq[i] == Qt::Key_Meta) {
            winMod |= MOD_WIN;
        } else {
            key = QtKeyToWin(keySeq[i]);
        }
    }

    if (!RegisterHotKey((HWND)winId(), id, winMod, key)) {
        qDebug() << "Error activating hotkey!";
    } else {
        Registered.insert(id);
    }
    #elif defined(Q_OS_LINUX)
    regLinuxHotkey(keySeq, id);
    #endif
    #if defined(Q_OS_MAC)
    unregisterHotkey(id);

    EventHotKeyRef gMyHotKeyRef;
    EventHotKeyID gMyHotKeyID;
    EventTypeSpec eventType;
    eventType.eventClass=kEventClassKeyboard;
    eventType.eventKind=kEventHotKeyPressed;

    InstallApplicationEventHandler(&macHotkeyHandler, 1, &eventType, this, NULL);

    gMyHotKeyID.signature = uint32_t(id);
    gMyHotKeyID.id=uint32_t(id);

    UKeyData macKey = QtKeyToMac(keySeq);

    RegisterEventHotKey(macKey.key, macKey.mods, gMyHotKeyID,
        GetApplicationEventTarget(), 0, &gMyHotKeyRef);

    HotkeyRefs[id] = gMyHotKeyRef;

    #endif
}

void UGlobalHotkeys::unregisterHotkey(size_t id) {
    #if defined(Q_OS_WIN)
    Q_ASSERT(Registered.find(id) != Registered.end() && "Unregistered hotkey");
    UnregisterHotKey((HWND)winId(), id);
    Registered.remove(id);
    #elif defined(Q_OS_LINUX)
    unregLinuxHotkey(id);
    #endif
    #if defined(Q_OS_MAC)
    if (HotkeyRefs.find(id) != HotkeyRefs.end()) {
        UnregisterEventHotKey(HotkeyRefs[id]);
    }
    #endif
}

void UGlobalHotkeys::unregisterAllHotkeys()
{
#ifdef Q_OS_WIN
	QSet<size_t> Temp = Registered;
    for (size_t id : Temp)
        this->unregisterHotkey(id);
#elif defined(Q_OS_LINUX)
    for (size_t id :Registered.keys())
        this->unregisterHotkey(id);
#endif
}

UGlobalHotkeys::~UGlobalHotkeys() {
    #if defined(Q_OS_WIN)
    for (QSet<size_t>::iterator i = Registered.begin(); i != Registered.end(); i++) {
        UnregisterHotKey((HWND)winId(), *i);
    }
    #elif defined(UGLOBALHOTKEY_X11)
    if (X11Connection) {
        for (size_t id : Registered.keys()) {
            unregLinuxHotkey(id);
        }
        qApp->removeNativeEventFilter(this);
    }
    #endif
}

#if defined(Q_OS_MAC)
void UGlobalHotkeys::onHotkeyPressed(size_t id) {
    emit activated(id);
}
#endif

#if defined(Q_OS_WIN)
bool UGlobalHotkeys::winEvent(MSG * message, UNativeEventResult * result) {
    Q_UNUSED(result);
    if (message->message == WM_HOTKEY) {
        size_t id = message->wParam;
        Q_ASSERT(Registered.find(id) != Registered.end() && "Unregistered hotkey");
        emit activated(id);
    }
    return false;
}

bool UGlobalHotkeys::nativeEvent(const QByteArray &eventType,
                                       void *message, UNativeEventResult *result)
{
    Q_UNUSED(eventType);
    return winEvent((MSG*)message, result);
}

#elif defined(Q_OS_LINUX)

bool UGlobalHotkeys::nativeEventFilter(const QByteArray &eventType, void *message, UNativeEventResult *result) {
    Q_UNUSED(result);
    if (eventType != "xcb_generic_event_t") {
        return false;
    }
    return linuxEvent(message);
}

#if defined(UGLOBALHOTKEY_X11)

bool UGlobalHotkeys::linuxEvent(void *message)
{
    xcb_generic_event_t *event = static_cast<xcb_generic_event_t*>(message);
    if ( (event->response_type & ~0x80) == XCB_KEY_PRESS ) {
        xcb_key_press_event_t *ev = (xcb_key_press_event_t*)event;
        auto ind = Registered.key( {ev->detail, (ev->state & HOTKEY_MODS)} );

        if (ind == 0) // this is not hotkeys
            return false;

        emit activated(ind);
        return true;
    }
    return false;
}

void UGlobalHotkeys::regLinuxHotkey(const UKeySequence &keySeq, size_t id)
{
    if (!X11Connection) {
        return;
    }

    UHotkeyData data;
    try {
        UKeyData keyData = QtKeyToLinux(keySeq);
        data.keyCode = KeysymToKeycode(X11Connection, keyData.key);
        data.mods = keyData.mods;
    } catch (UException &e) {
        qWarning() << "Hotkey not registered:" << e.what();
        return;
    }
    if (data.keyCode == 0) {
        qWarning() << "Hotkey not registered: the key is not on this keyboard";
        return;
    }

    // Checked requests, so that a key combination another program already
    // holds is noticed here instead of surfacing as a stray X error later.
    bool failed = false;
    for (uint16_t lock : LOCK_MODS) {
        xcb_void_cookie_t cookie = xcb_grab_key_checked(X11Connection, 1, X11Wid, data.mods | lock, data.keyCode,
            XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC);
        if (xcb_generic_error_t *error = xcb_request_check(X11Connection, cookie)) {
            failed = true;
            free(error);
        }
    }
    if (failed) {
        for (uint16_t lock : LOCK_MODS) {
            xcb_ungrab_key(X11Connection, data.keyCode, X11Wid, data.mods | lock);
        }
        xcb_flush(X11Connection);
        qWarning() << "Hotkey not registered: the key combination is in use by another program";
        return;
    }

    Registered.insert(id, data);
}

void UGlobalHotkeys::unregLinuxHotkey(size_t id)
{
    if (!X11Connection || !Registered.contains(id)) {
        return;
    }
    UHotkeyData data = Registered.take(id);
    for (uint16_t lock : LOCK_MODS) {
        xcb_ungrab_key(X11Connection, data.keyCode, X11Wid, data.mods | lock);
    }
    xcb_flush(X11Connection);
}

#else

bool UGlobalHotkeys::linuxEvent(void *message)
{
    Q_UNUSED(message);
    return false;
}

void UGlobalHotkeys::regLinuxHotkey(const UKeySequence &keySeq, size_t id)
{
    Q_UNUSED(keySeq);
    Q_UNUSED(id);
}

void UGlobalHotkeys::unregLinuxHotkey(size_t id)
{
    Q_UNUSED(id);
}

#endif
#endif
