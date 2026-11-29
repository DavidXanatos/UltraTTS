#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class QLocalServer;

//
// Makes UltraTTS a single instance per user, and lets that instance be driven
// from the command line:
//
//     UltraTTS --read        read the selected text (queued after what is being read)
//     UltraTTS --read-now    read the selected text now
//     UltraTTS --add         append the selected text to the document
//     UltraTTS --pause       pause / resume
//     UltraTTS --next        skip to the next section
//     UltraTTS --prev        back to the previous section
//     UltraTTS --stop        stop reading
//     UltraTTS --clipboard   read the clipboard
//     UltraTTS --ocr         pick a piece of the screen and read the text in it
//     UltraTTS --speak TEXT  read the given text
//     UltraTTS --voices      open the voice manager
//     UltraTTS --show        bring up the window
//
// These are the actions of the global hotkeys. Binding the commands to keys in
// the desktop's shortcut settings gives the same result where the application
// cannot register hotkeys itself, which is the case under Wayland.
//
class CRemoteControl : public QObject
{
	Q_OBJECT

public:
	CRemoteControl(QObject* parent = nullptr);

	// Turns the command line into a command; empty if there is none. Returns
	// false, after printing the usage, if it makes no sense. "help" is returned
	// for --help, with the usage already printed.
	static bool ParseArguments(const QStringList& Arguments, QString& Command);

	// True if an instance is running and took the command.
	bool SendToRunning(const QString& Command);

	// Become the instance others talk to.
	void Listen();

signals:
	void Command(const QString& Command);

private slots:
	void OnConnection();

private:
	static QString ServerName();

	QLocalServer* m_pServer;
};
