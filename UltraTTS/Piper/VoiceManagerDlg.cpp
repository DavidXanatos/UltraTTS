#include "stdafx.h"
#include "VoiceManagerDlg.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSslSocket>
#include <QStandardPaths>

namespace
{

enum EColumn
{
	eVoice = 0,
	eQuality,
	eSize,
	eStatus,
	eColumnCount
};

const int KeyRole = Qt::UserRole;

QString FormatSize(qint64 Size)
{
	if (Size <= 0)
		return QString();
	if (Size < 1024 * 1024)
		return QString("%1 KB").arg(qMax<qint64>(1, Size / 1024));
	return QString("%1 MB").arg(Size / (1024.0 * 1024.0), 0, 'f', 1);
}

// Something to say when trying a voice out, in the voice's own language where
// there is a sentence for it. Any other voice reads the English one - with an
// accent, but it still shows what the voice sounds like.
QString SampleText(const QString& Family)
{
	static const struct { const char* Family; const char* Text; } Samples[] = {
		{ "de", "Dies ist ein Beispiel für diese Stimme. Sie kann Ihnen beliebige Texte vorlesen." },
		{ "en", "This is a sample of this voice. It can read any text aloud for you." },
		{ "fr", "Voici un exemple de cette voix. Elle peut lire vos textes à haute voix." },
		{ "es", "Este es un ejemplo de esta voz. Puede leer sus textos en voz alta." },
		{ "it", "Questo è un esempio di questa voce. Può leggere i tuoi testi ad alta voce." },
		{ "pt", "Este é um exemplo desta voz. Ela pode ler os seus textos em voz alta." },
		{ "nl", "Dit is een voorbeeld van deze stem. Ze kan teksten hardop voorlezen." },
		{ "pl", "To jest przykład tego głosu. Może czytać teksty na głos." },
		{ "cs", "Toto je ukázka tohoto hlasu. Umí číst texty nahlas." },
		{ "ru", "Это пример этого голоса. Он может читать тексты вслух." },
		{ "uk", "Це приклад цього голосу. Він може читати тексти вголос." },
		{ "sv", "Det här är ett exempel på den här rösten. Den kan läsa texter högt." },
		{ "da", "Dette er et eksempel på denne stemme. Den kan læse tekster højt." },
		{ "fi", "Tämä on esimerkki tästä äänestä. Se voi lukea tekstejä ääneen." },
		{ "hu", "Ez egy példa erre a hangra. Fel tudja olvasni a szövegeket." },
		{ "tr", "Bu, bu sesin bir örneğidir. Metinleri yüksek sesle okuyabilir." },
	};
	for (const auto& Sample : Samples)
	{
		if (Family == Sample.Family)
			return QString::fromUtf8(Sample.Text);
	}
	return QString::fromUtf8(Samples[1].Text);
}

}

QString CVoiceManagerDlg::DefaultRepository()
{
	return "https://huggingface.co/rhasspy/piper-voices/resolve/main/";
}

QString CVoiceManagerDlg::VoicesDir(QSettings* pCfg)
{
	QString AppDir = QCoreApplication::applicationDirPath();
	QString Dir = pCfg->value("VoicesDir").toString();
	if (Dir.isEmpty())
		return AppDir + "/voices";
	// A relative path is relative to the program, not to wherever it happened
	// to be started from - the point being that the directory can be moved.
	return QDir::cleanPath(QDir(AppDir).absoluteFilePath(Dir));
}

CVoiceManagerDlg::CVoiceManagerDlg(QSettings* pCfg, QWidget* parent)
	: QDialog(parent)
{
	m_pCfg = pCfg;
	m_VoicesDir = VoicesDir(pCfg);
	QDir().mkpath(m_VoicesDir);

	m_bActive = false;
	m_TotalSize = 0;
	m_DoneSize = 0;
	m_bCanceled = false;
	m_bFirstPopulate = true;
	m_pReply = nullptr;

	m_pNet = new QNetworkAccessManager(this);
	m_pCurl = new QProcess(this);
	connect(m_pCurl, SIGNAL(finished(int, QProcess::ExitStatus)), this, SLOT(OnCurlFinished(int)));
	m_pCurlTimer = new QTimer(this);
	connect(m_pCurlTimer, SIGNAL(timeout()), this, SLOT(OnCurlPoll()));

	setWindowTitle(tr("Voice Manager"));
	resize(760, 560);

	QVBoxLayout* pLayout = new QVBoxLayout(this);

	QHBoxLayout* pRepoLayout = new QHBoxLayout();
	pRepoLayout->addWidget(new QLabel(tr("Repository:")));
	m_pRepo = new QComboBox();
	m_pRepo->setEditable(true);
	m_pRepo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_pRepo->setToolTip(tr("Where voices are downloaded from: a base URL with a voices.json catalog,\n"
		"laid out like the Piper project's collection. A mirror of it can be entered here."));
	QStringList Repos = m_pCfg->value("VoiceRepositories").toStringList();
	if (!Repos.contains(DefaultRepository()))
		Repos.prepend(DefaultRepository());
	m_pRepo->addItems(Repos);
	m_pRepo->setCurrentText(m_pCfg->value("VoiceRepository", DefaultRepository()).toString());
	pRepoLayout->addWidget(m_pRepo);
	m_pRefresh = new QPushButton(tr("Refresh list"));
	connect(m_pRefresh, SIGNAL(clicked()), SLOT(OnRefresh()));
	pRepoLayout->addWidget(m_pRefresh);
	pLayout->addLayout(pRepoLayout);

	QHBoxLayout* pFilterLayout = new QHBoxLayout();
	pFilterLayout->addWidget(new QLabel(tr("Find:")));
	m_pFilter = new QLineEdit();
	m_pFilter->setPlaceholderText(tr("Language or voice name"));
	m_pFilter->setClearButtonEnabled(true);
	connect(m_pFilter, SIGNAL(textChanged(QString)), SLOT(OnFilter()));
	pFilterLayout->addWidget(m_pFilter);
	m_pInstalledOnly = new QCheckBox(tr("Installed only"));
	connect(m_pInstalledOnly, SIGNAL(toggled(bool)), SLOT(OnFilter()));
	pFilterLayout->addWidget(m_pInstalledOnly);
	pLayout->addLayout(pFilterLayout);

	m_pTree = new QTreeWidget();
	m_pTree->setColumnCount(eColumnCount);
	m_pTree->setHeaderLabels(QStringList() << tr("Voice") << tr("Quality") << tr("Size") << tr("Status"));
	m_pTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_pTree->setRootIsDecorated(true);
	m_pTree->setUniformRowHeights(true);
	m_pTree->header()->setStretchLastSection(true);
	m_pTree->headerItem()->setToolTip(eQuality, tr("x_low and low: 16 kHz, small and fast.\nmedium: 22 kHz, the usual choice.\nhigh: 22 kHz, a larger model that takes longer to compute."));
	m_pTree->setColumnWidth(eVoice, 380);
	m_pTree->setColumnWidth(eQuality, 90);
	m_pTree->setColumnWidth(eSize, 90);
	connect(m_pTree, SIGNAL(itemSelectionChanged()), SLOT(OnSelection()));
	connect(m_pTree, SIGNAL(itemActivated(QTreeWidgetItem*, int)), SLOT(OnItemActivated(QTreeWidgetItem*, int)));
	pLayout->addWidget(m_pTree);

	m_pStatus = new QLabel();
	m_pStatus->setWordWrap(true);
	pLayout->addWidget(m_pStatus);

	m_pProgress = new QProgressBar();
	m_pProgress->setRange(0, 1000);
	m_pProgress->setTextVisible(false);
	m_pProgress->hide();
	pLayout->addWidget(m_pProgress);

	QHBoxLayout* pButtons = new QHBoxLayout();
	m_pDownload = new QPushButton(tr("Download"));
	connect(m_pDownload, SIGNAL(clicked()), SLOT(OnDownload()));
	pButtons->addWidget(m_pDownload);
	m_pDelete = new QPushButton(tr("Delete"));
	connect(m_pDelete, SIGNAL(clicked()), SLOT(OnDelete()));
	pButtons->addWidget(m_pDelete);
	m_pTest = new QPushButton(tr("Test"));
	m_pTest->setToolTip(tr("Read a sample sentence with the selected voice"));
	connect(m_pTest, SIGNAL(clicked()), SLOT(OnTest()));
	pButtons->addWidget(m_pTest);
	m_pInfo = new QPushButton(tr("Info..."));
	m_pInfo->setToolTip(tr("Details and license of the selected voice"));
	connect(m_pInfo, SIGNAL(clicked()), SLOT(OnInfo()));
	pButtons->addWidget(m_pInfo);
	pButtons->addStretch();
	m_pCancel = new QPushButton(tr("Cancel download"));
	connect(m_pCancel, SIGNAL(clicked()), SLOT(OnCancel()));
	m_pCancel->hide();
	pButtons->addWidget(m_pCancel);
	m_pClose = new QPushButton(tr("Close"));
	connect(m_pClose, SIGNAL(clicked()), SLOT(reject()));
	pButtons->addWidget(m_pClose);
	pLayout->addLayout(pButtons);

	QLabel* pNote = new QLabel(tr("Voices are stored in %1. They come from the Piper project's collection and "
		"each has its own license - see Info.").arg(QDir::toNativeSeparators(m_VoicesDir)));
	pNote->setWordWrap(true);
	QFont Small = pNote->font();
	Small.setPointSizeF(Small.pointSizeF() * 0.9);
	pNote->setFont(Small);
	pLayout->addWidget(pNote);

	// Start from the list fetched last time, so the dialog is usable at once
	// and offline; only without one is the repository asked right away.
	QFile Cache(m_VoicesDir + "/voices.json");
	QString Error;
	if (Cache.open(QIODevice::ReadOnly) && LoadCatalog(Cache.readAll(), Error))
	{
		Populate();
		m_pStatus->setText(tr("%1 voices available, list from %2. Use \"Refresh list\" to look for new ones.")
			.arg(m_Catalog.size()).arg(QLocale().toString(QFileInfo(Cache).lastModified().date(), QLocale::ShortFormat)));
	}
	else
	{
		AddLocalVoices();
		Populate();
		m_bFirstPopulate = true; // the real list is still to come
		QTimer::singleShot(0, this, SLOT(OnRefresh()));
	}

	OnSelection();
}

CVoiceManagerDlg::~CVoiceManagerDlg()
{
	AbortTransfers();
}

void CVoiceManagerDlg::reject()
{
	AbortTransfers();
	QDialog::reject();
}

QString CVoiceManagerDlg::Repository() const
{
	QString Repo = m_pRepo->currentText().trimmed();
	if (Repo.isEmpty())
		Repo = DefaultRepository();
	if (!Repo.endsWith('/'))
		Repo += '/';
	return Repo;
}

QString CVoiceManagerDlg::VoiceFile(const QString& Key, const QString& Suffix) const
{
	return m_VoicesDir + "/" + Key + Suffix;
}

bool CVoiceManagerDlg::IsInstalled(const QString& Key) const
{
	return QFile::exists(VoiceFile(Key, ".onnx")) && QFile::exists(VoiceFile(Key, ".onnx.json"));
}

//////////////////////////////////////////////////////////////////////////////
// Catalog

bool CVoiceManagerDlg::LoadCatalog(const QByteArray& Data, QString& Error)
{
	QJsonParseError ParseError;
	QJsonDocument Doc = QJsonDocument::fromJson(Data, &ParseError);
	if (!Doc.isObject())
	{
		Error = tr("The voice list is not valid (%1).").arg(ParseError.errorString());
		return false;
	}

	QMap<QString, SVoiceInfo> Catalog;
	QJsonObject Root = Doc.object();
	for (auto I = Root.constBegin(); I != Root.constEnd(); ++I)
	{
		QJsonObject Voice = I.value().toObject();
		QJsonObject Language = Voice.value("language").toObject();
		QJsonObject Files = Voice.value("files").toObject();

		SVoiceInfo Info;
		Info.Key = Voice.value("key").toString(I.key());
		Info.Name = Voice.value("name").toString(Info.Key);
		Info.LangCode = Language.value("code").toString();
		Info.Family = Language.value("family").toString();
		Info.Native = Language.value("name_native").toString();
		Info.Language = Language.value("name_english").toString(Info.LangCode);
		QString Country = Language.value("country_english").toString();
		if (!Country.isEmpty())
			Info.Language += " (" + Country + ")";
		Info.Quality = Voice.value("quality").toString();
		Info.Speakers = qMax(1, Voice.value("num_speakers").toInt(1));

		bool bModel = false, bConfig = false;
		for (auto J = Files.constBegin(); J != Files.constEnd(); ++J)
		{
			QJsonObject File = J.value().toObject();
			SFile Entry;
			Entry.Path = J.key();
			Entry.Size = (qint64)File.value("size_bytes").toDouble();
			Entry.Md5 = File.value("md5_digest").toString();
			// The paths end up in URLs and decide file names; one that tries
			// to leave the repository is not something to follow.
			if (Entry.Path.contains("..") || Entry.Path.startsWith('/') || Entry.Path.contains("://"))
				continue;
			bModel = bModel || Entry.Path.endsWith(".onnx");
			bConfig = bConfig || Entry.Path.endsWith(".onnx.json");
			Info.Size += Entry.Size;
			Info.Files.append(Entry);
		}
		if (!bModel || !bConfig || Info.Key.isEmpty() || Info.Key.contains('/') || Info.Key.contains(".."))
			continue;

		Catalog.insert(Info.Key, Info);
	}

	if (Catalog.isEmpty())
	{
		Error = tr("The voice list contains no voices.");
		return false;
	}

	m_Catalog = Catalog;
	AddLocalVoices();
	return true;
}

// Voices that are installed without being in the catalog - copied in by hand,
// or from another repository. They are listed too, so they can be tried out
// and deleted like any other.
void CVoiceManagerDlg::AddLocalVoices()
{
	QDir Dir(m_VoicesDir);
	foreach(const QString& FileName, Dir.entryList(QStringList() << "*.onnx", QDir::Files, QDir::Name))
	{
		QString Key = FileName.left(FileName.length() - 5);
		if (m_Catalog.contains(Key) || !IsInstalled(Key))
			continue;

		SVoiceInfo Info;
		Info.Key = Key;
		Info.Name = Key;
		Info.bLocalOnly = true;
		Info.Size = QFileInfo(Dir.filePath(FileName)).size();

		QFile ConfigFile(VoiceFile(Key, ".onnx.json"));
		if (ConfigFile.open(QIODevice::ReadOnly))
		{
			QJsonObject Config = QJsonDocument::fromJson(ConfigFile.readAll()).object();
			QJsonObject Language = Config.value("language").toObject();
			Info.LangCode = Language.value("code").toString();
			Info.Family = Language.value("family").toString();
			Info.Native = Language.value("name_native").toString();
			Info.Language = Language.value("name_english").toString();
			QString Country = Language.value("country_english").toString();
			if (!Info.Language.isEmpty() && !Country.isEmpty())
				Info.Language += " (" + Country + ")";
			Info.Quality = Config.value("audio").toObject().value("quality").toString();
			Info.Speakers = qMax(1, Config.value("num_speakers").toInt(1));
		}
		if (Info.Language.isEmpty())
			Info.Language = tr("Other");

		m_Catalog.insert(Key, Info);
	}
}

void CVoiceManagerDlg::Populate()
{
	QString Filter = m_pFilter->text().trimmed();
	bool bInstalledOnly = m_pInstalledOnly->isChecked();

	QSet<QString> Selected;
	foreach(QTreeWidgetItem* pItem, SelectedVoices())
		Selected.insert(pItem->data(eVoice, KeyRole).toString());

	m_pTree->clear();

	QString SystemFamily = QLocale::system().name().section('_', 0, 0);
	QString SystemCode = QLocale::system().name();

	QMap<QString, QTreeWidgetItem*> Groups;
	QTreeWidgetItem* pSystemGroup = nullptr;
	QTreeWidgetItem* pSystemFamilyGroup = nullptr;

	foreach(const SVoiceInfo& Info, m_Catalog)
	{
		bool bInstalled = IsInstalled(Info.Key);
		if (bInstalledOnly && !bInstalled)
			continue;
		if (!Filter.isEmpty()
			&& !Info.Language.contains(Filter, Qt::CaseInsensitive)
			&& !Info.Native.contains(Filter, Qt::CaseInsensitive)
			&& !Info.LangCode.contains(Filter, Qt::CaseInsensitive)
			&& !Info.Key.contains(Filter, Qt::CaseInsensitive))
			continue;

		QTreeWidgetItem* pGroup = Groups.value(Info.Language);
		if (!pGroup)
		{
			pGroup = new QTreeWidgetItem();
			QString Title = Info.Language;
			if (!Info.Native.isEmpty() && !Info.Language.startsWith(Info.Native))
				Title += QString::fromUtf8(" \xE2\x80\x93 ") + Info.Native;
			pGroup->setText(eVoice, Title);
			QFont Bold = pGroup->font(eVoice);
			Bold.setBold(true);
			pGroup->setFont(eVoice, Bold);
			pGroup->setFlags(Qt::ItemIsEnabled);
			Groups.insert(Info.Language, pGroup);

			if (Info.LangCode == SystemCode)
				pSystemGroup = pGroup;
			else if (Info.Family == SystemFamily && !pSystemFamilyGroup)
				pSystemFamilyGroup = pGroup;
		}

		QTreeWidgetItem* pItem = new QTreeWidgetItem(pGroup);
		pItem->setData(eVoice, KeyRole, Info.Key);
		UpdateItem(pItem);
		if (Selected.contains(Info.Key))
			pItem->setSelected(true);
		if (bInstalled || !Filter.isEmpty() || bInstalledOnly)
			pGroup->setData(eVoice, Qt::UserRole + 1, true); // expand
	}

	// QMap iterates sorted by key, which is the language name.
	foreach(QTreeWidgetItem* pGroup, Groups)
	{
		m_pTree->addTopLevelItem(pGroup);
		if (pGroup->data(eVoice, Qt::UserRole + 1).toBool())
			pGroup->setExpanded(true);
	}

	// On opening, start out at the user's own language.
	if (!pSystemGroup)
		pSystemGroup = pSystemFamilyGroup;
	if (m_bFirstPopulate && pSystemGroup && Filter.isEmpty())
	{
		m_bFirstPopulate = false;
		pSystemGroup->setExpanded(true);
		// Deferred: before the dialog has been laid out there is nothing to
		// scroll yet.
		QTreeWidget* pTree = m_pTree;
		QString Title = pSystemGroup->text(eVoice);
		QTimer::singleShot(0, pTree, [pTree, Title]() {
			QList<QTreeWidgetItem*> Found = pTree->findItems(Title, Qt::MatchExactly, eVoice);
			if (!Found.isEmpty())
				pTree->scrollToItem(Found.first(), QAbstractItemView::PositionAtTop);
		});
	}

	OnSelection();
}

void CVoiceManagerDlg::UpdateItem(QTreeWidgetItem* pItem)
{
	QString Key = pItem->data(eVoice, KeyRole).toString();
	const SVoiceInfo Info = m_Catalog.value(Key);

	QString Name = Info.Name;
	if (Info.Speakers > 1)
		Name += tr(" (%1 speakers)").arg(Info.Speakers);
	pItem->setText(eVoice, Name);
	pItem->setToolTip(eVoice, Key);
	pItem->setText(eQuality, Info.Quality);
	pItem->setText(eSize, FormatSize(Info.Size));
	pItem->setTextAlignment(eSize, Qt::AlignRight | Qt::AlignVCenter);

	bool bInstalled = IsInstalled(Key);
	QString Status;
	if (bInstalled)
		Status = Info.bLocalOnly ? tr("Installed (not in this repository)") : tr("Installed");
	pItem->setText(eStatus, Status);

	QFont Font = m_pTree->font();
	Font.setBold(bInstalled);
	for (int i = 0; i < eColumnCount; i++)
		pItem->setFont(i, Font);
}

QList<QTreeWidgetItem*> CVoiceManagerDlg::SelectedVoices() const
{
	QList<QTreeWidgetItem*> Items;
	foreach(QTreeWidgetItem* pItem, m_pTree->selectedItems())
	{
		if (!pItem->data(eVoice, KeyRole).toString().isEmpty())
			Items.append(pItem);
	}
	return Items;
}

void CVoiceManagerDlg::OnFilter()
{
	Populate();
}

void CVoiceManagerDlg::OnSelection()
{
	int Installed = 0, Missing = 0;
	QList<QTreeWidgetItem*> Items = SelectedVoices();
	foreach(QTreeWidgetItem* pItem, Items)
	{
		QString Key = pItem->data(eVoice, KeyRole).toString();
		if (IsInstalled(Key))
			Installed++;
		else if (!m_Catalog.value(Key).bLocalOnly)
			Missing++;
	}

	m_pDownload->setEnabled(!m_bActive && Missing > 0);
	m_pDelete->setEnabled(!m_bActive && Installed > 0);
	m_pTest->setEnabled(Items.size() == 1 && Installed == 1);
	m_pInfo->setEnabled(Items.size() == 1);
}

void CVoiceManagerDlg::OnItemActivated(QTreeWidgetItem* pItem, int Column)
{
	Q_UNUSED(Column);
	QString Key = pItem->data(eVoice, KeyRole).toString();
	if (Key.isEmpty())
		return;
	if (IsInstalled(Key))
		OnTest();
	else if (!m_bActive)
		OnDownload();
}

//////////////////////////////////////////////////////////////////////////////
// Actions

void CVoiceManagerDlg::OnRefresh()
{
	if (m_bActive)
		return;

	QString Repo = Repository();
	m_pCfg->setValue("VoiceRepository", Repo);
	QStringList Repos = m_pCfg->value("VoiceRepositories").toStringList();
	if (!Repos.contains(Repo) && Repo != DefaultRepository())
	{
		Repos.append(Repo);
		m_pCfg->setValue("VoiceRepositories", Repos);
	}

	STransfer Transfer;
	Transfer.Url = QUrl(Repo + "voices.json");
	Transfer.Target = m_VoicesDir + "/voices.json";
	Enqueue(Transfer);
}

void CVoiceManagerDlg::OnDownload()
{
	if (m_bActive)
		return;

	QString Repo = Repository();
	foreach(QTreeWidgetItem* pItem, SelectedVoices())
	{
		QString Key = pItem->data(eVoice, KeyRole).toString();
		const SVoiceInfo Info = m_Catalog.value(Key);
		if (IsInstalled(Key) || Info.bLocalOnly)
			continue;

		// The model last: it is the file that makes the voice count as
		// installed, so an interrupted download leaves nothing half usable.
		QList<STransfer> Small, Large;
		foreach(const SFile& File, Info.Files)
		{
			STransfer Transfer;
			Transfer.Url = QUrl(Repo + File.Path);
			Transfer.Size = File.Size;
			Transfer.Md5 = File.Md5;
			Transfer.Voice = Key;
			if (File.Path.endsWith(".onnx.json"))
				Transfer.Target = VoiceFile(Key, ".onnx.json");
			else if (File.Path.endsWith(".onnx"))
				Transfer.Target = VoiceFile(Key, ".onnx");
			else if (File.Path.endsWith("MODEL_CARD"))
				Transfer.Target = VoiceFile(Key, ".MODEL_CARD");
			else
				continue;
			(File.Path.endsWith(".onnx") ? Large : Small).append(Transfer);
		}
		foreach(const STransfer& Transfer, Small + Large)
			Enqueue(Transfer);

		pItem->setText(eStatus, tr("Waiting..."));
	}
}

void CVoiceManagerDlg::OnDelete()
{
	QStringList Keys;
	foreach(QTreeWidgetItem* pItem, SelectedVoices())
	{
		QString Key = pItem->data(eVoice, KeyRole).toString();
		if (IsInstalled(Key))
			Keys.append(Key);
	}
	if (Keys.isEmpty())
		return;

	QString Question = Keys.size() == 1
		? tr("Delete the voice %1?").arg(Keys.first())
		: tr("Delete these %1 voices?\n\n%2").arg(Keys.size()).arg(Keys.join("\n"));
	if (QMessageBox::question(this, windowTitle(), Question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
		return;

	bool bRepopulate = false;
	foreach(const QString& Key, Keys)
	{
		QFile::remove(VoiceFile(Key, ".onnx"));
		QFile::remove(VoiceFile(Key, ".onnx.json"));
		QFile::remove(VoiceFile(Key, ".MODEL_CARD"));
		// Once deleted, a voice the repository does not have is gone for good.
		if (m_Catalog.value(Key).bLocalOnly)
		{
			m_Catalog.remove(Key);
			bRepopulate = true;
		}
	}

	if (bRepopulate || m_pInstalledOnly->isChecked())
		Populate();
	else
	{
		foreach(QTreeWidgetItem* pItem, SelectedVoices())
			UpdateItem(pItem);
		OnSelection();
	}
}

void CVoiceManagerDlg::OnTest()
{
	QList<QTreeWidgetItem*> Items = SelectedVoices();
	if (Items.size() != 1)
		return;
	QString Key = Items.first()->data(eVoice, KeyRole).toString();
	if (!IsInstalled(Key))
		return;
	QString Family = m_Catalog.value(Key).Family;
	if (Family.isEmpty())
		Family = Key.section('_', 0, 0);
	emit TestVoice(Key, SampleText(Family));
}

void CVoiceManagerDlg::OnInfo()
{
	QList<QTreeWidgetItem*> Items = SelectedVoices();
	if (Items.size() != 1)
		return;
	QString Key = Items.first()->data(eVoice, KeyRole).toString();
	const SVoiceInfo Info = m_Catalog.value(Key);

	QString Text = QString("<b>%1</b><br>").arg(Key.toHtmlEscaped());
	Text += tr("Language: %1").arg(Info.Language.toHtmlEscaped()) + "<br>";
	if (!Info.Quality.isEmpty())
		Text += tr("Quality: %1").arg(Info.Quality.toHtmlEscaped()) + "<br>";
	Text += tr("Speakers: %1").arg(Info.Speakers) + "<br>";
	if (Info.Size > 0)
		Text += tr("Size: %1").arg(FormatSize(Info.Size)) + "<br>";

	// The model card is where a voice states its dataset and license.
	QString CardUrl;
	foreach(const SFile& File, Info.Files)
	{
		if (File.Path.endsWith("MODEL_CARD"))
			CardUrl = Repository() + File.Path;
	}

	QMessageBox Box(this);
	Box.setWindowTitle(tr("Voice Information"));
	Box.setTextFormat(Qt::RichText);
	Box.setText(Text);

	QFile Card(VoiceFile(Key, ".MODEL_CARD"));
	if (Card.open(QIODevice::ReadOnly))
		Box.setDetailedText(QString::fromUtf8(Card.readAll()));
	else if (CardUrl.isEmpty())
		Box.setInformativeText(tr("No model card is available for this voice."));
	else
		Box.setInformativeText(tr("The model card with the voice's dataset and license is downloaded along with the voice."));

	QPushButton* pOnline = nullptr;
	if (!CardUrl.isEmpty())
		pOnline = Box.addButton(tr("Open model card online"), QMessageBox::ActionRole);
	Box.addButton(QMessageBox::Close);
	Box.exec();
	if (pOnline && Box.clickedButton() == pOnline)
		QDesktopServices::openUrl(QUrl(CardUrl));
}

void CVoiceManagerDlg::OnCancel()
{
	AbortTransfers();
}

//////////////////////////////////////////////////////////////////////////////
// Transfers

void CVoiceManagerDlg::SetBusy(bool bBusy)
{
	m_bActive = bBusy;
	m_pRefresh->setEnabled(!bBusy);
	m_pRepo->setEnabled(!bBusy);
	m_pProgress->setVisible(bBusy);
	m_pCancel->setVisible(bBusy);
	OnSelection();
}

void CVoiceManagerDlg::Enqueue(const STransfer& Transfer)
{
	if (!m_bActive)
	{
		m_TotalSize = 0;
		m_DoneSize = 0;
		m_Failed.clear();
		m_bCanceled = false;
	}

	m_Queue.append(Transfer);
	m_TotalSize += Transfer.Size;

	if (!m_bActive)
	{
		SetBusy(true);
		StartNext();
	}
}

void CVoiceManagerDlg::StartNext()
{
	if (m_Queue.isEmpty())
	{
		SetBusy(false);
		if (m_bCanceled)
			m_pStatus->setText(tr("Download cancelled."));
		else if (!m_Failed.isEmpty())
			m_pStatus->setText(tr("Failed: %1").arg(m_Failed.join("; ")));
		else if (m_TotalSize > 0)
			m_pStatus->setText(tr("Download complete."));
		return;
	}

	m_Current = m_Queue.takeFirst();
	m_WriteError.clear();
	QString Part = m_Current.Target + ".part";
	QString Name = QFileInfo(m_Current.Target).fileName();

	if (m_Current.Voice.isEmpty())
		m_pStatus->setText(tr("Fetching the voice list..."));
	else
		m_pStatus->setText(tr("Downloading %1...").arg(Name));
	ShowProgress(0);

	//
	// Qt needs the system's OpenSSL for https, and finds it only if it is a
	// version Qt was built for - which on an older distribution it may not be.
	// curl is there on practically every system and does the job just as well,
	// so it stands in rather than leaving the voice manager without a network.
	//
	bool bNeedTls = m_Current.Url.scheme() == "https";
	if (!bNeedTls || QSslSocket::supportsSsl())
	{
		m_File.setFileName(Part);
		if (!m_File.open(QIODevice::WriteOnly | QIODevice::Truncate))
		{
			FinishTransfer(tr("cannot write to %1 (%2)").arg(QDir::toNativeSeparators(Part), m_File.errorString()));
			return;
		}

		QNetworkRequest Request(m_Current.Url);
		Request.setHeader(QNetworkRequest::UserAgentHeader, "UltraTTS");
		Request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
		m_pReply = m_pNet->get(Request);
		connect(m_pReply, SIGNAL(readyRead()), this, SLOT(OnReplyReadyRead()));
		connect(m_pReply, SIGNAL(downloadProgress(qint64, qint64)), this, SLOT(OnReplyProgress(qint64, qint64)));
		connect(m_pReply, SIGNAL(finished()), this, SLOT(OnReplyFinished()));
		return;
	}

	QString Curl = QStandardPaths::findExecutable("curl");
	if (Curl.isEmpty())
	{
		FinishTransfer(tr("no way to make a secure connection: the system has no OpenSSL library usable by Qt, and curl is not installed"));
		return;
	}
	QFile::remove(Part);
	m_pCurl->start(Curl, QStringList() << "--location" << "--fail" << "--silent" << "--show-error"
		<< "--connect-timeout" << "30" << "--user-agent" << "UltraTTS" << "--output" << Part << m_Current.Url.toString(QUrl::FullyEncoded));
	m_pCurlTimer->start(250);
}

void CVoiceManagerDlg::ShowProgress(qint64 Current)
{
	if (m_TotalSize <= 0)
	{
		m_pProgress->setRange(0, 0); // busy indicator
		return;
	}
	m_pProgress->setRange(0, 1000);
	m_pProgress->setValue((int)qBound((qint64)0, (m_DoneSize + Current) * 1000 / m_TotalSize, (qint64)1000));

	if (!m_Current.Voice.isEmpty())
	{
		m_pStatus->setText(tr("Downloading %1 - %2 of %3").arg(QFileInfo(m_Current.Target).fileName(),
			FormatSize(m_DoneSize + Current).isEmpty() ? QString("0 MB") : FormatSize(m_DoneSize + Current), FormatSize(m_TotalSize)));
	}
}

void CVoiceManagerDlg::OnReplyReadyRead()
{
	if (!m_pReply || !m_WriteError.isEmpty())
		return;
	QByteArray Data = m_pReply->readAll();
	if (m_File.write(Data) != Data.size())
	{
		// Typically a full disk. No point in receiving the rest.
		m_WriteError = tr("cannot write to %1 (%2)").arg(QDir::toNativeSeparators(m_File.fileName()), m_File.errorString());
		m_pReply->abort();
	}
}

void CVoiceManagerDlg::OnReplyProgress(qint64 Received, qint64 Total)
{
	Q_UNUSED(Total);
	ShowProgress(Received);
}

void CVoiceManagerDlg::OnReplyFinished()
{
	if (!m_pReply)
		return;

	QNetworkReply* pReply = m_pReply;
	m_pReply = nullptr;
	pReply->deleteLater();

	if (m_WriteError.isEmpty() && pReply->error() == QNetworkReply::NoError)
		m_File.write(pReply->readAll());
	m_File.close();

	QString Error;
	if (!m_WriteError.isEmpty())
		Error = m_WriteError;
	else if (pReply->error() != QNetworkReply::NoError)
		Error = pReply->errorString();
	FinishTransfer(Error);
}

void CVoiceManagerDlg::OnCurlPoll()
{
	ShowProgress(QFileInfo(m_Current.Target + ".part").size());
}

void CVoiceManagerDlg::OnCurlFinished(int ExitCode)
{
	m_pCurlTimer->stop();
	QString Error;
	if (m_pCurl->exitStatus() != QProcess::NormalExit || ExitCode != 0)
	{
		Error = QString::fromLocal8Bit(m_pCurl->readAllStandardError()).trimmed();
		if (Error.isEmpty())
			Error = tr("curl failed (%1)").arg(ExitCode);
	}
	FinishTransfer(Error);
}

// Size and checksum as the catalog states them. What gets loaded into the
// speech engine should be what the repository says it published.
bool CVoiceManagerDlg::Verify(const STransfer& Transfer, QString& Error)
{
	QFile File(Transfer.Target + ".part");
	if (!File.open(QIODevice::ReadOnly))
	{
		Error = tr("the downloaded file is missing");
		return false;
	}
	if (Transfer.Size > 0 && File.size() != Transfer.Size)
	{
		Error = tr("incomplete download (%1 of %2 bytes)").arg(File.size()).arg(Transfer.Size);
		return false;
	}
	if (!Transfer.Md5.isEmpty())
	{
		QCryptographicHash Hash(QCryptographicHash::Md5);
		if (!Hash.addData(&File) || QString::fromLatin1(Hash.result().toHex()).compare(Transfer.Md5, Qt::CaseInsensitive) != 0)
		{
			Error = tr("the downloaded file is damaged (checksum mismatch)");
			return false;
		}
	}
	return true;
}

void CVoiceManagerDlg::FinishTransfer(const QString& TransferError)
{
	QString Error = TransferError;
	QString Part = m_Current.Target + ".part";
	QString Name = QFileInfo(m_Current.Target).fileName();
	const QString Voice = m_Current.Voice;

	if (m_bCanceled)
	{
		QFile::remove(Part);
	}
	else if (Voice.isEmpty())
	{
		// The catalog: only replaces the cached one if it makes sense.
		QFile File(Part);
		QByteArray Data;
		if (Error.isEmpty() && File.open(QIODevice::ReadOnly))
			Data = File.readAll();
		File.close();
		if (Error.isEmpty() && LoadCatalog(Data, Error))
		{
			QFile::remove(m_Current.Target);
			QFile::rename(Part, m_Current.Target);
			Populate();
			m_pStatus->setText(tr("%1 voices available.").arg(m_Catalog.size()));
		}
		else
		{
			QFile::remove(Part);
			m_Failed.append(tr("fetching the voice list from %1: %2").arg(m_Current.Url.toString(), Error));
		}
	}
	else
	{
		if (Error.isEmpty())
			Verify(m_Current, Error);
		if (Error.isEmpty())
		{
			QFile::remove(m_Current.Target);
			if (!QFile::rename(Part, m_Current.Target))
				Error = tr("cannot write to %1").arg(QDir::toNativeSeparators(m_Current.Target));
		}

		if (!Error.isEmpty())
		{
			QFile::remove(Part);
			// The model card is a courtesy; a voice works without it.
			if (!m_Current.Target.endsWith(".MODEL_CARD"))
			{
				m_Failed.append(QString("%1: %2").arg(Name, Error));

				// Without one of its files the voice is of no use: drop what
				// is still queued for it and what has already arrived.
				for (int i = m_Queue.size() - 1; i >= 0; i--)
				{
					if (m_Queue[i].Voice == Voice)
					{
						m_TotalSize -= m_Queue[i].Size;
						m_Queue.removeAt(i);
					}
				}
				QFile::remove(VoiceFile(Voice, ".onnx"));
				QFile::remove(VoiceFile(Voice, ".onnx.json"));
				QFile::remove(VoiceFile(Voice, ".MODEL_CARD"));
			}
		}
	}

	m_DoneSize += m_Current.Size;

	if (!Voice.isEmpty())
	{
		bool bMore = false;
		foreach(const STransfer& Transfer, m_Queue)
			bMore = bMore || Transfer.Voice == Voice;
		if (!bMore)
		{
			for (QTreeWidgetItemIterator I(m_pTree); *I; ++I)
			{
				if ((*I)->data(eVoice, KeyRole).toString() == Voice)
					UpdateItem(*I);
			}
		}
	}

	m_Current = STransfer();
	StartNext();
}

void CVoiceManagerDlg::AbortTransfers()
{
	if (!m_bActive)
		return;

	m_bCanceled = true;
	QStringList Voices;
	foreach(const STransfer& Transfer, m_Queue)
		Voices.append(Transfer.Voice);
	Voices.append(m_Current.Voice);
	m_Queue.clear();

	// Both end up in FinishTransfer, which cleans up and - the queue being
	// empty - winds the whole thing down.
	if (m_pReply)
		m_pReply->abort();
	else if (m_pCurl->state() != QProcess::NotRunning)
	{
		m_pCurl->kill();
		m_pCurl->waitForFinished(2000);
	}

	// Voices that were only partly fetched.
	Voices.removeDuplicates();
	foreach(const QString& Voice, Voices)
	{
		if (Voice.isEmpty() || QFile::exists(VoiceFile(Voice, ".onnx")))
			continue;
		QFile::remove(VoiceFile(Voice, ".onnx.json"));
		QFile::remove(VoiceFile(Voice, ".MODEL_CARD"));
	}

	for (QTreeWidgetItemIterator I(m_pTree); *I; ++I)
	{
		if (!(*I)->data(eVoice, KeyRole).toString().isEmpty())
			UpdateItem(*I);
	}
}
