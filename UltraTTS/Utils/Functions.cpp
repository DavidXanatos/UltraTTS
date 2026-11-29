#include "stdafx.h"
#include "Functions.h"

StrPair Split2(const QString& String, QString Separator, bool Back)
{
	int Sep = Back ? String.lastIndexOf(Separator) : String.indexOf(Separator);
	if (Sep != -1)
		return qMakePair(String.left(Sep).trimmed(), String.mid(Sep + Separator.length()).trimmed());
	return qMakePair(String.trimmed(), QString());
}

QStringList SplitStr(const QString& String, QString Separator)
{
	QStringList List = String.split(Separator);
	for (int i = 0; i < List.count(); i++)
	{
		List[i] = List[i].trimmed();
		if (List[i].isEmpty())
			List.removeAt(i--);
	}
	return List;
}

#ifdef _WIN32

void SendCtrlC()
{
	INPUT ip;
	ip.type = INPUT_KEYBOARD;
	ip.ki.wScan = 0;
	ip.ki.time = 0;
	ip.ki.dwExtraInfo = 0;

	// Press the "Ctrl" key
	ip.ki.wVk = VK_CONTROL;
	ip.ki.dwFlags = 0; // 0 for key press
	SendInput(1, &ip, sizeof(INPUT));

	// Press the "V" key
	ip.ki.wVk = 'C';
	ip.ki.dwFlags = 0; // 0 for key press
	SendInput(1, &ip, sizeof(INPUT));

	// Release the "V" key
	ip.ki.wVk = 'C';
	ip.ki.dwFlags = KEYEVENTF_KEYUP;
	SendInput(1, &ip, sizeof(INPUT));

	// Release the "Ctrl" key
	ip.ki.wVk = VK_CONTROL;
	ip.ki.dwFlags = KEYEVENTF_KEYUP;
	SendInput(1, &ip, sizeof(INPUT));
}

#else

#include <QGuiApplication>
#include <QLibrary>

//
// X11 only, through the XTest extension. Both libraries are loaded at run time
// rather than linked: libXtst is not installed everywhere, and without it the
// application should still start and simply not offer this.
//
bool CanSendCtrlC()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 2, 0) && QT_CONFIG(xcb)
	if (!qGuiApp->nativeInterface<QNativeInterface::QX11Application>())
		return false;
	QLibrary XTst("libXtst.so.6");
	return XTst.load();
#else
	return false;
#endif
}

void SendCtrlC()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 2, 0) && QT_CONFIG(xcb)
	auto* pX11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
	if (!pX11)
		return;

	typedef unsigned char (*XKeysymToKeycode_t)(void* display, unsigned long keysym);
	typedef int (*XTestFakeKeyEvent_t)(void* display, unsigned int keycode, int is_press, unsigned long delay);
	typedef int (*XFlush_t)(void* display);

	static QLibrary X11("libX11.so.6");
	static QLibrary XTst("libXtst.so.6");
	static XKeysymToKeycode_t pKeysymToKeycode = (XKeysymToKeycode_t)X11.resolve("XKeysymToKeycode");
	static XFlush_t pFlush = (XFlush_t)X11.resolve("XFlush");
	static XTestFakeKeyEvent_t pFakeKeyEvent = (XTestFakeKeyEvent_t)XTst.resolve("XTestFakeKeyEvent");
	if (!pKeysymToKeycode || !pFlush || !pFakeKeyEvent)
		return;

	void* pDisplay = pX11->display();
	unsigned int Control = pKeysymToKeycode(pDisplay, 0xffe3); // XK_Control_L
	unsigned int C = pKeysymToKeycode(pDisplay, 0x0063); // XK_c
	if (!Control || !C)
		return;

	pFakeKeyEvent(pDisplay, Control, 1, 0);
	pFakeKeyEvent(pDisplay, C, 1, 0);
	pFakeKeyEvent(pDisplay, C, 0, 0);
	pFakeKeyEvent(pDisplay, Control, 0, 0);
	pFlush(pDisplay);
#endif
}

#endif