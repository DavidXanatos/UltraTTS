#pragma once

#include <QDialog>
#include <QStringList>

class QLabel;
class QListWidget;
class QListWidgetItem;
class QNetworkAccessManager;
class QNetworkReply;
class QProcess;
class QProgressBar;
class QPushButton;
class QSettings;
class QFile;

//
// The languages Tesseract recognizes: which to use, and getting those that
// are not there yet. A language is one file, <code>.traineddata, in the
// ocr directory; English and German come with the program, the others
// are downloaded from Tesseract's "tessdata_fast" repository, a few megabytes
// each.
//
// Checked languages are the ones used. The more are checked the slower and
// the less certain the recognition gets, so it is the languages one actually
// reads that belong here, not all of them.
//
// Settings: Ocr/TessLanguages, and Ocr/TessRepository for another source.
//
class COcrLangDlg : public QDialog
{
	Q_OBJECT

public:
	COcrLangDlg(QSettings* pCfg, QWidget* parent = nullptr);
	~COcrLangDlg();

	static QString DefaultRepository();

private slots:
	void OnOk();
	void OnReadyRead();
	void OnProgress(qint64 Done, qint64 Total);
	void OnFinished();
	void OnCurlFinished(int ExitCode);

protected:
	void reject() override;

private:
	void Populate();
	void StartNext();
	void SetBusy(bool bBusy);
	void Save();
	void Finish(QString Error);

	QSettings*	m_pCfg;
	QString		m_DataDir;

	QListWidget*	m_pList;
	QLabel*			m_pStatus;
	QProgressBar*	m_pProgress;
	QPushButton*	m_pOk;
	QPushButton*	m_pCancel;

	QNetworkAccessManager* m_pNet;
	QNetworkReply*	m_pReply;
	QFile*			m_pFile;
	QProcess*		m_pCurl; // stands in where Qt has no TLS, see StartNext
	QStringList		m_Queue;
	QString			m_Current;
	QStringList		m_Failed;
};
