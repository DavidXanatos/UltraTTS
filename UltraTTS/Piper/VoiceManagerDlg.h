#pragma once

#include <QDialog>
#include <QFile>
#include <QList>
#include <QMap>
#include <QString>
#include <QUrl>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QNetworkAccessManager;
class QNetworkReply;
class QProcess;
class QProgressBar;
class QPushButton;
class QSettings;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

//
// Lists the voices a Piper voice repository offers and downloads them into the
// voices directory, which by default is "voices" next to the program - the
// application stays one self-contained directory.
//
// A repository is a base URL with a voices.json catalog at its top and the
// voice files below it, the layout of
// https://huggingface.co/rhasspy/piper-voices - the Piper project's own
// collection and the default here. A mirror of it works just as well.
//
class CVoiceManagerDlg : public QDialog
{
	Q_OBJECT

public:
	CVoiceManagerDlg(QSettings* pCfg, QWidget* parent = nullptr);
	virtual ~CVoiceManagerDlg();

	// Where voices are kept: the VoicesDir setting, or "voices" next to the
	// program.
	static QString VoicesDir(QSettings* pCfg);

	static QString DefaultRepository();

signals:
	// Asks the application to speak a sample with an installed voice.
	void TestVoice(const QString& Voice, const QString& Text);

protected:
	void reject() override;

private slots:
	void OnRefresh();
	void OnDownload();
	void OnDelete();
	void OnTest();
	void OnInfo();
	void OnCancel();
	void OnFilter();
	void OnSelection();
	void OnItemActivated(QTreeWidgetItem* pItem, int Column);

	void OnReplyReadyRead();
	void OnReplyProgress(qint64 Received, qint64 Total);
	void OnReplyFinished();
	void OnCurlFinished(int ExitCode);
	void OnCurlPoll();

private:
	struct SFile
	{
		QString Path;	// relative to the repository
		qint64 Size = 0;
		QString Md5;
	};

	struct SVoiceInfo
	{
		QString Key;		// de_DE-thorsten-medium; also the file name
		QString Name;
		QString LangCode;
		QString Language;	// "German (Germany)"
		QString Native;
		QString Family;		// de
		QString Quality;
		int Speakers = 1;
		QList<SFile> Files;
		qint64 Size = 0;
		bool bLocalOnly = false; // installed, but not in the catalog
	};

	// One file to fetch.
	struct STransfer
	{
		QUrl Url;
		QString Target;
		qint64 Size = 0;	// 0 if not known in advance
		QString Md5;
		QString Voice;		// empty for the catalog
	};

	bool		LoadCatalog(const QByteArray& Data, QString& Error);
	void		AddLocalVoices();
	void		Populate();
	void		UpdateItem(QTreeWidgetItem* pItem);
	bool		IsInstalled(const QString& Key) const;
	QString		VoiceFile(const QString& Key, const QString& Suffix) const;
	QList<QTreeWidgetItem*> SelectedVoices() const;
	QString		Repository() const;

	void		Enqueue(const STransfer& Transfer);
	void		StartNext();
	void		FinishTransfer(const QString& Error);
	void		AbortTransfers();
	void		SetBusy(bool bBusy);
	void		ShowProgress(qint64 Current);
	bool		Verify(const STransfer& Transfer, QString& Error);

	QSettings*	m_pCfg;
	QString		m_VoicesDir;

	QMap<QString, SVoiceInfo> m_Catalog;

	QComboBox*	m_pRepo;
	QPushButton* m_pRefresh;
	QLineEdit*	m_pFilter;
	QCheckBox*	m_pInstalledOnly;
	QTreeWidget* m_pTree;
	QLabel*		m_pStatus;
	QProgressBar* m_pProgress;
	QPushButton* m_pDownload;
	QPushButton* m_pDelete;
	QPushButton* m_pTest;
	QPushButton* m_pInfo;
	QPushButton* m_pCancel;
	QPushButton* m_pClose;

	// Transfers run one at a time.
	QList<STransfer> m_Queue;
	STransfer	m_Current;
	bool		m_bActive;
	qint64		m_TotalSize;	// of everything queued in this round
	qint64		m_DoneSize;		// of the files already finished
	QStringList	m_Failed;
	bool		m_bCanceled;
	bool		m_bFirstPopulate;

	QNetworkAccessManager* m_pNet;
	QNetworkReply* m_pReply;
	QFile		m_File;
	QProcess*	m_pCurl;
	QTimer*		m_pCurlTimer;
	QString		m_WriteError;
};
