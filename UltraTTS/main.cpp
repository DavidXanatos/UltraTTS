#include "stdafx.h"
#include "UltraTTS.h"
#include <QtWidgets/QApplication>

#ifdef USE_PIPER
#include "Piper/RemoteControl.h"
#endif

int main(int argc, char *argv[])
{
#if defined(_WIN32) && QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
	// Qt 6 makes the process DPI aware itself, per monitor, and must be left to.
	SetProcessDPIAware();
#endif
	QApplication a(argc, argv);

#ifdef USE_PIPER
	//
	// One instance per user, and a second start talks to the first: a plain
	// start brings its window up, "UltraTTS --read" and friends do what the
	// global hotkeys do. That makes them bindable in the desktop's own
	// shortcut settings, which is the only way to get global hotkeys where an
	// application cannot grab keys itself - under Wayland, that is. On Windows
	// it serves scripts and shortcuts.
	//
	QString Command;
	if (!CRemoteControl::ParseArguments(a.arguments(), Command))
		return 2;
	if (Command == "help")
		return 0;

	CRemoteControl Remote;
	if (Remote.SendToRunning(Command.isEmpty() ? QString("show") : Command))
		return 0;
	Remote.Listen();
#endif

	CUltraTTS w;
#ifdef USE_PIPER
	QObject::connect(&Remote, SIGNAL(Command(QString)), &w, SLOT(on_remote_command(QString)));
	if (!Command.isEmpty())
		QMetaObject::invokeMethod(&w, "on_remote_command", Qt::QueuedConnection, Q_ARG(QString, Command));
#endif
	w.show();
	return a.exec();
}
