#include "stdafx.h"
#include "OcrLangDlg.h"
#include "Ocr.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSslSocket>
#include <QStandardPaths>

namespace {

// What tessdata_fast has, by Tesseract's codes.
struct SLang
{
	const char* Code;
	const char* Name;
};

const SLang Langs[] = {
	{ "afr", "Afrikaans" }, { "sqi", "Albanian" }, { "amh", "Amharic" }, { "ara", "Arabic" }, { "hye", "Armenian" },
	{ "asm", "Assamese" }, { "aze", "Azerbaijani" }, { "aze_cyrl", "Azerbaijani (Cyrillic)" }, { "eus", "Basque" },
	{ "bel", "Belarusian" }, { "ben", "Bengali" }, { "bos", "Bosnian" }, { "bre", "Breton" }, { "bul", "Bulgarian" },
	{ "mya", "Burmese" }, { "cat", "Catalan" }, { "ceb", "Cebuano" }, { "chr", "Cherokee" },
	{ "chi_sim", "Chinese (Simplified)" }, { "chi_sim_vert", "Chinese (Simplified, vertical)" },
	{ "chi_tra", "Chinese (Traditional)" }, { "chi_tra_vert", "Chinese (Traditional, vertical)" },
	{ "cos", "Corsican" }, { "hrv", "Croatian" }, { "ces", "Czech" }, { "dan", "Danish" }, { "div", "Dhivehi" },
	{ "nld", "Dutch" }, { "dzo", "Dzongkha" }, { "eng", "English" }, { "enm", "English (Middle)" }, { "epo", "Esperanto" },
	{ "est", "Estonian" }, { "fao", "Faroese" }, { "fil", "Filipino" }, { "fin", "Finnish" }, { "fra", "French" },
	{ "frm", "French (Middle)" }, { "fry", "Frisian (Western)" }, { "glg", "Galician" }, { "kat", "Georgian" },
	{ "kat_old", "Georgian (Old)" }, { "deu", "German" }, { "deu_latf", "German (Fraktur)" }, { "ell", "Greek" },
	{ "grc", "Greek (Ancient)" }, { "guj", "Gujarati" }, { "hat", "Haitian" }, { "heb", "Hebrew" }, { "hin", "Hindi" },
	{ "hun", "Hungarian" }, { "isl", "Icelandic" }, { "ind", "Indonesian" }, { "iku", "Inuktitut" }, { "gle", "Irish" },
	{ "ita", "Italian" }, { "ita_old", "Italian (Old)" }, { "jpn", "Japanese" }, { "jpn_vert", "Japanese (vertical)" },
	{ "jav", "Javanese" }, { "kan", "Kannada" }, { "kaz", "Kazakh" }, { "khm", "Khmer" }, { "kor", "Korean" },
	{ "kor_vert", "Korean (vertical)" }, { "kmr", "Kurdish (Kurmanji)" }, { "kir", "Kyrgyz" }, { "lao", "Lao" },
	{ "lat", "Latin" }, { "lav", "Latvian" }, { "lit", "Lithuanian" }, { "ltz", "Luxembourgish" }, { "mkd", "Macedonian" },
	{ "msa", "Malay" }, { "mal", "Malayalam" }, { "mlt", "Maltese" }, { "mri", "Maori" }, { "mar", "Marathi" },
	{ "mon", "Mongolian" }, { "nep", "Nepali" }, { "nor", "Norwegian" }, { "oci", "Occitan" }, { "ori", "Oriya" },
	{ "pus", "Pashto" }, { "fas", "Persian" }, { "pol", "Polish" }, { "por", "Portuguese" }, { "pan", "Punjabi" },
	{ "que", "Quechua" }, { "ron", "Romanian" }, { "rus", "Russian" }, { "san", "Sanskrit" }, { "gla", "Scottish Gaelic" },
	{ "srp", "Serbian" }, { "srp_latn", "Serbian (Latin)" }, { "snd", "Sindhi" }, { "sin", "Sinhala" }, { "slk", "Slovak" },
	{ "slv", "Slovenian" }, { "spa", "Spanish" }, { "spa_old", "Spanish (Old)" }, { "sun", "Sundanese" }, { "swa", "Swahili" },
	{ "swe", "Swedish" }, { "syr", "Syriac" }, { "tgk", "Tajik" }, { "tam", "Tamil" }, { "tat", "Tatar" }, { "tel", "Telugu" },
	{ "tha", "Thai" }, { "bod", "Tibetan" }, { "tir", "Tigrinya" }, { "ton", "Tongan" }, { "tur", "Turkish" },
	{ "uig", "Uyghur" }, { "ukr", "Ukrainian" }, { "urd", "Urdu" }, { "uzb", "Uzbek" }, { "uzb_cyrl", "Uzbek (Cyrillic)" },
	{ "vie", "Vietnamese" }, { "cym", "Welsh" }, { "yid", "Yiddish" }, { "yor", "Yoruba" },
};

}

QString COcrLangDlg::DefaultRepository()
{
	return "https://github.com/tesseract-ocr/tessdata_fast/raw/main/";
}

COcrLangDlg::COcrLangDlg(QSettings* pCfg, QWidget* parent)
	: QDialog(parent)
{
	m_pCfg = pCfg;
	m_DataDir = COcr::TessDataDir(pCfg);
	m_pReply = nullptr;
	m_pFile = nullptr;
	m_pCurl = new QProcess(this);
	connect(m_pCurl, SIGNAL(finished(int, QProcess::ExitStatus)), this, SLOT(OnCurlFinished(int)));

	m_pNet = new QNetworkAccessManager(this);

	setWindowTitle(tr("Text recognition languages"));
	resize(380, 460);

	QVBoxLayout* pLayout = new QVBoxLayout(this);

	QLabel* pInfo = new QLabel(tr("Check the languages to recognize. Those not installed yet are downloaded, a few megabytes each.\n"
		"Check only what you read: every added language makes the recognition slower and less certain."), this);
	pInfo->setWordWrap(true);
	pLayout->addWidget(pInfo);

	m_pList = new QListWidget(this);
	pLayout->addWidget(m_pList);

	m_pStatus = new QLabel(this);
	m_pStatus->setWordWrap(true);
	pLayout->addWidget(m_pStatus);

	m_pProgress = new QProgressBar(this);
	m_pProgress->setVisible(false);
	pLayout->addWidget(m_pProgress);

	QHBoxLayout* pButtons = new QHBoxLayout();
	pButtons->addStretch();
	m_pOk = new QPushButton(tr("OK"), this);
	m_pOk->setDefault(true);
	m_pCancel = new QPushButton(tr("Cancel"), this);
	pButtons->addWidget(m_pOk);
	pButtons->addWidget(m_pCancel);
	pLayout->addLayout(pButtons);

	connect(m_pOk, SIGNAL(clicked()), this, SLOT(OnOk()));
	connect(m_pCancel, SIGNAL(clicked()), this, SLOT(reject()));

	Populate();
}

COcrLangDlg::~COcrLangDlg()
{
}

void COcrLangDlg::Populate()
{
	QStringList Installed = COcr::TessInstalled(m_pCfg);
	QStringList Used = COcr::TessLanguages(m_pCfg);

	QStringList Known;
	QList<QListWidgetItem*> Top, Rest;
	for (size_t i = 0; i < sizeof(Langs) / sizeof(Langs[0]); i++)
	{
		QString Code = Langs[i].Code;
		Known.append(Code);
		bool bInstalled = Installed.contains(Code);

		QListWidgetItem* pItem = new QListWidgetItem(bInstalled ? tr("%1 - installed").arg(Langs[i].Name) : QString(Langs[i].Name));
		pItem->setData(Qt::UserRole, Code);
		pItem->setData(Qt::UserRole + 1, bInstalled);
		pItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
		pItem->setCheckState(Used.contains(Code) ? Qt::Checked : Qt::Unchecked);
		pItem->setToolTip(Code);
		(bInstalled ? Top : Rest).append(pItem);
	}

	// Data put there by hand, for a language - or a model - not in the list.
	foreach(const QString& Code, Installed)
	{
		if (Known.contains(Code))
			continue;
		QListWidgetItem* pItem = new QListWidgetItem(tr("%1 - installed").arg(Code));
		pItem->setData(Qt::UserRole, Code);
		pItem->setData(Qt::UserRole + 1, true);
		pItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
		pItem->setCheckState(Used.contains(Code) ? Qt::Checked : Qt::Unchecked);
		Top.append(pItem);
	}

	// What is there comes first, the rest by name as the table has it.
	m_pList->clear();
	foreach(QListWidgetItem* pItem, Top + Rest)
		m_pList->addItem(pItem);
}

void COcrLangDlg::SetBusy(bool bBusy)
{
	m_pList->setEnabled(!bBusy);
	m_pOk->setEnabled(!bBusy);
	m_pProgress->setVisible(bBusy);
}

void COcrLangDlg::Save()
{
	QStringList Installed = COcr::TessInstalled(m_pCfg);
	QStringList Used;
	for (int i = 0; i < m_pList->count(); i++)
	{
		QListWidgetItem* pItem = m_pList->item(i);
		QString Code = pItem->data(Qt::UserRole).toString();
		if (pItem->checkState() == Qt::Checked && Installed.contains(Code))
			Used.append(Code);
	}
	m_pCfg->setValue("Ocr/TessLanguages", Used.join("+"));
}

void COcrLangDlg::OnOk()
{
	QStringList Installed = COcr::TessInstalled(m_pCfg);

	m_Queue.clear();
	m_Failed.clear();
	for (int i = 0; i < m_pList->count(); i++)
	{
		QListWidgetItem* pItem = m_pList->item(i);
		QString Code = pItem->data(Qt::UserRole).toString();
		if (pItem->checkState() == Qt::Checked && !Installed.contains(Code))
			m_Queue.append(Code);
	}

	if (m_Queue.isEmpty())
	{
		Save();
		accept();
		return;
	}

	if (!QDir().mkpath(m_DataDir))
	{
		m_pStatus->setText(tr("Cannot create %1").arg(QDir::toNativeSeparators(m_DataDir)));
		return;
	}

	SetBusy(true);
	StartNext();
}

void COcrLangDlg::StartNext()
{
	if (m_Queue.isEmpty())
	{
		SetBusy(false);
		Save();
		if (m_Failed.isEmpty())
		{
			accept();
			return;
		}
		// Stay open, so that what went wrong can be read.
		Populate();
		m_pStatus->setText(tr("Could not download: %1").arg(m_Failed.join(", ")));
		return;
	}

	m_Current = m_Queue.takeFirst();
	m_pStatus->setText(tr("Downloading %1...").arg(m_Current));
	m_pProgress->setRange(0, 0);

	QString Repository = m_pCfg->value("Ocr/TessRepository", DefaultRepository()).toString();
	if (!Repository.endsWith('/'))
		Repository += '/';
	QUrl Url(Repository + m_Current + ".traineddata");

	// To a temporary name: a download that broke off must not look like a
	// language that is installed.
	QString Part = m_DataDir + "/" + m_Current + ".traineddata.part";

	//
	// Qt needs the system's OpenSSL for https, and finds it only if it is a
	// version Qt was built for - which on an older Linux it may not be. curl
	// is there on practically every system and stands in, as it does for the
	// voice downloads.
	//
	if (Url.scheme() == "https" && !QSslSocket::supportsSsl())
	{
		QString Curl = QStandardPaths::findExecutable("curl");
		if (Curl.isEmpty())
		{
			m_pStatus->setText(tr("No way to make a secure connection: the system has no OpenSSL library usable by Qt, and curl is not installed"));
			m_Queue.clear();
			SetBusy(false);
			return;
		}
		QFile::remove(Part);
		m_pCurl->start(Curl, QStringList() << "--location" << "--fail" << "--silent" << "--show-error"
			<< "--connect-timeout" << "30" << "--user-agent" << "UltraTTS" << "--output" << Part << Url.toString(QUrl::FullyEncoded));
		return;
	}

	m_pFile = new QFile(Part, this);
	if (!m_pFile->open(QIODevice::WriteOnly | QIODevice::Truncate))
	{
		m_pStatus->setText(tr("Cannot write to %1").arg(QDir::toNativeSeparators(m_DataDir)));
		delete m_pFile;
		m_pFile = nullptr;
		m_Queue.clear();
		SetBusy(false);
		return;
	}

	QNetworkRequest Request(Url);
	Request.setHeader(QNetworkRequest::UserAgentHeader, "UltraTTS");
	Request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	m_pReply = m_pNet->get(Request);
	connect(m_pReply, SIGNAL(readyRead()), this, SLOT(OnReadyRead()));
	connect(m_pReply, SIGNAL(downloadProgress(qint64, qint64)), this, SLOT(OnProgress(qint64, qint64)));
	connect(m_pReply, SIGNAL(finished()), this, SLOT(OnFinished()));
}

void COcrLangDlg::OnReadyRead()
{
	if (m_pReply && m_pFile)
		m_pFile->write(m_pReply->readAll());
}

void COcrLangDlg::OnProgress(qint64 Done, qint64 Total)
{
	if (Total > 0)
	{
		m_pProgress->setRange(0, 1000);
		m_pProgress->setValue((int)(Done * 1000 / Total));
	}
}

void COcrLangDlg::OnFinished()
{
	if (!m_pReply || !m_pFile)
		return;

	m_pFile->write(m_pReply->readAll());
	m_pFile->close();

	QString Error;
	if (m_pReply->error() != QNetworkReply::NoError)
		Error = m_pReply->errorString();

	m_pReply->deleteLater();
	m_pReply = nullptr;
	delete m_pFile;
	m_pFile = nullptr;

	Finish(Error);
}

void COcrLangDlg::OnCurlFinished(int ExitCode)
{
	if (m_Current.isEmpty())
		return; // canceled

	QString Error;
	if (m_pCurl->exitStatus() != QProcess::NormalExit || ExitCode != 0)
	{
		Error = QString::fromLocal8Bit(m_pCurl->readAllStandardError()).trimmed();
		if (Error.isEmpty())
			Error = tr("curl failed (%1)").arg(ExitCode);
	}
	Finish(Error);
}

// The download of m_Current has ended, one way or the other.
void COcrLangDlg::Finish(QString Error)
{
	QString Final = m_DataDir + "/" + m_Current + ".traineddata";
	QString Part = Final + ".part";

	if (Error.isEmpty() && QFileInfo(Part).size() < 10000) // an error page, not language data
		Error = tr("not found");
	if (Error.isEmpty())
	{
		QFile::remove(Final);
		if (!QFile::rename(Part, Final))
			Error = tr("cannot write the file");
	}
	if (!Error.isEmpty())
	{
		QFile::remove(Part);
		m_Failed.append(QString("%1 (%2)").arg(m_Current).arg(Error));
	}
	m_Current.clear();

	StartNext();
}

void COcrLangDlg::reject()
{
	if (m_pCurl->state() != QProcess::NotRunning)
	{
		// Cancel while curl is downloading.
		m_Queue.clear();
		QString Part = m_DataDir + "/" + m_Current + ".traineddata.part";
		m_Current.clear();
		m_pCurl->kill();
		m_pCurl->waitForFinished(3000);
		QFile::remove(Part);
		SetBusy(false);
		m_pStatus->setText(tr("Download canceled"));
		Populate();
		return;
	}
	if (m_pReply)
	{
		// Cancel while downloading: stop that, keep what is complete.
		m_Queue.clear();
		QNetworkReply* pReply = m_pReply;
		m_pReply = nullptr;
		pReply->abort();
		pReply->deleteLater();
		if (m_pFile)
		{
			QString Part = m_pFile->fileName();
			m_pFile->close();
			delete m_pFile;
			m_pFile = nullptr;
			QFile::remove(Part);
		}
		SetBusy(false);
		m_pStatus->setText(tr("Download canceled"));
		Populate();
		return;
	}
	QDialog::reject();
}
