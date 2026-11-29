#pragma once

#include <QWidget>
#include <QAbstractNativeEventFilter>
#include <QSet>

//
// On Linux global hotkeys are an X11 feature: keys are grabbed on the root
// window. Building without libxcb (UGLOBALHOTKEY_NO_X11) or running without an
// X11 connection - under Wayland - leaves this class in place but inert.
//
#if defined(Q_OS_LINUX) && !defined(UGLOBALHOTKEY_NO_X11)
#define UGLOBALHOTKEY_X11
#endif

#if defined(UGLOBALHOTKEY_X11)
#include <xcb/xcb.h>
#elif defined(Q_OS_MAC)
#include <Carbon/Carbon.h>
#endif

#include "ukeysequence.h"
#include "uexception.h"
#include "uglobal.h"

// The type of the result argument of native event handlers.
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
typedef qintptr UNativeEventResult;
#else
typedef long UNativeEventResult;
#endif

#if defined(Q_OS_LINUX)
struct UHotkeyData {
    unsigned int keyCode;
    int mods;
    bool operator ==(const UHotkeyData& data) const {
        return data.keyCode == this->keyCode && data.mods == this->mods;
    }
};
#endif

class UGLOBALHOTKEY_EXPORT UGlobalHotkeys : public QWidget
        #if defined(Q_OS_LINUX)
        , public QAbstractNativeEventFilter
        #endif
{
    Q_OBJECT
public:
    explicit UGlobalHotkeys(QWidget *parent = 0);
    void registerHotkey(const QString& keySeq, size_t id = 1);
    void registerHotkey(const UKeySequence& keySeq, size_t id = 1);
    void unregisterHotkey(size_t id = 1);
    void unregisterAllHotkeys();
    // Whether the hotkey is in effect. Registering can fail without notice,
    // most commonly because another program holds the key combination.
    bool isRegistered(size_t id) const;
    ~UGlobalHotkeys();
protected:
    #if defined(Q_OS_WIN)
    bool winEvent (MSG * message, UNativeEventResult * result);
    bool nativeEvent(const QByteArray &eventType, void *message, UNativeEventResult *result);
    #elif defined(Q_OS_LINUX)
    bool nativeEventFilter(const QByteArray &eventType, void *message, UNativeEventResult *result);
    bool linuxEvent(void *message);
    void regLinuxHotkey(const UKeySequence& keySeq, size_t id);
    void unregLinuxHotkey(size_t id);
    #endif
public:
    #if defined (Q_OS_MAC)
    void onHotkeyPressed(size_t id);
    #endif
signals:
    void activated(size_t id);
private:
    #if defined(Q_OS_WIN)
    QSet<size_t> Registered;
    #elif defined(Q_OS_LINUX)
    QHash<size_t, UHotkeyData> Registered;
    #if defined(UGLOBALHOTKEY_X11)
    xcb_connection_t* X11Connection;
    xcb_window_t X11Wid;
    #endif
    #elif defined(Q_OS_MAC)
    QHash<size_t, EventHotKeyRef> HotkeyRefs;
    #endif
};
