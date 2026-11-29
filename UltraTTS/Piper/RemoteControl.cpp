#include "stdafx.h"
#include "RemoteControl.h"

#include <QLocalServer>
#include <QLocalSocket>

#include <cstdio>
#ifndef _WIN32
#include <unistd.h>
#endif

CRemoteControl::CRemoteControl(QObject* parent)
	: QObject(parent)
{
	m_pServer = nullptr;
}

QString CRemoteControl::ServerName()
{
	// Per user: two people on one machine each get their own UltraTTS.
#ifdef _WIN32
	// The name of a pipe here; the user's name is hashed because it may
	// contain anything.
	return QString("UltraTTS-%1").arg((qulonglong)qHash(qEnvironmentVariable("USERNAME").toLower()));
#else
	return QString("UltraTTS-%1").arg((qulonglong)getuid());
#endif
}

bool CRemoteControl::ParseArguments(const QStringList& Arguments, QString& Command)
{
	static const char* Usage =
		"Usage: UltraTTS [command]\n"
		"\n"
		"Without a command UltraTTS starts, or shows its window if it is already running.\n"
		"With one, the running UltraTTS is told to (and started first if need be):\n"
		"\n"
		"  --read          read the selected text, after what is being read\n"
		"  --read-now      read the selected text now\n"
		"  --add           append the selected text to the document\n"
		"  --pause         pause or resume\n"
		"  --next          skip to the next section\n"
		"  --prev          go back to the previous section\n"
		"  --stop          stop reading\n"
		"  --clipboard     read the clipboard\n"
		"  --ocr           pick a piece of the screen and read the text in it\n"
		"  --speak TEXT    read TEXT\n"
		"  --voices        open the voice manager\n"
		"  --show          bring up the window\n"
		"\n"
		"Bound to keys in the desktop settings, these work as global hotkeys.\n";

	Command.clear();
	if (Arguments.size() < 2)
		return true;

	QString Arg = Arguments[1];
	if (Arg == "--help" || Arg == "-h")
	{
		fputs(Usage, stdout);
		Command = "help";
		return true;
	}

	static const char* Simple[] = { "read", "read-now", "add", "pause", "next", "prev", "stop", "clipboard", "ocr", "voices", "show" };
	for (const char* Name : Simple)
	{
		if (Arg == QString("--") + Name)
		{
			Command = Name;
			return true;
		}
	}

	if (Arg == "--speak" && Arguments.size() > 2)
	{
		Command = "speak:" + Arguments.mid(2).join(" ");
		return true;
	}

	fputs(Usage, stderr);
	return false;
}

bool CRemoteControl::SendToRunning(const QString& Command)
{
	QLocalSocket Socket;
	Socket.connectToServer(ServerName());
	if (!Socket.waitForConnected(500))
		return false;

	QByteArray Data = Command.toUtf8();
	Data.replace('\n', ' ');
	Data.append('\n');
	Socket.write(Data);
	Socket.waitForBytesWritten(2000);
	Socket.disconnectFromServer();
	if (Socket.state() != QLocalSocket::UnconnectedState)
		Socket.waitForDisconnected(1000);
	return true;
}

void CRemoteControl::Listen()
{
	if (m_pServer)
		return;

	m_pServer = new QLocalServer(this);
	m_pServer->setSocketOptions(QLocalServer::UserAccessOption);
	connect(m_pServer, SIGNAL(newConnection()), this, SLOT(OnConnection()));

	// Nobody answered, so a socket still lying around is left over from an
	// instance that did not get to clean up.
	if (!m_pServer->listen(ServerName()))
	{
		QLocalServer::removeServer(ServerName());
		m_pServer->listen(ServerName());
	}
}

void CRemoteControl::OnConnection()
{
	while (QLocalSocket* pSocket = m_pServer->nextPendingConnection())
	{
		connect(pSocket, &QLocalSocket::disconnected, pSocket, &QObject::deleteLater);
		auto Read = [this, pSocket]() {
			while (pSocket->canReadLine())
			{
				QString Line = QString::fromUtf8(pSocket->readLine()).trimmed();
				if (!Line.isEmpty())
					emit Command(Line);
			}
		};
		connect(pSocket, &QLocalSocket::readyRead, this, Read);
		// The command may well have arrived before the connection was picked up.
		Read();
	}
}
