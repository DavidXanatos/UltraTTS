#include "stdafx.h"

#include <QFile>
#include <QFileDialog>
#include <QTextStream>
#include <QMessageBox>
#if defined(QT_PRINTSUPPORT_LIB)
#include <QtPrintSupport/qtprintsupportglobal.h>
#if QT_CONFIG(printer)
#if QT_CONFIG(printdialog)
#include <QPrintDialog>
#endif // QT_CONFIG(printdialog)
#include <QPrinter>
#endif // QT_CONFIG(printer)
#endif // QT_PRINTSUPPORT_LIB
#include <QFont>
#include <QFontDialog>
#include <QClipboard>
#include <QRegularExpression>
#include "UltraTTS.h"
#include "OptionsDlg.h"
#include "../version.h"

#include "Sapi/TTS.h"

#ifdef USE_PIPER
#include "Piper/TTSPiper.h"
#include "Piper/TTSMix.h"
#include "Piper/VoiceManagerDlg.h"
#endif

// Whether printing is available: only with the PrintSupport module, and then
// only if Qt was built with printer support. QT_CONFIG(printer) cannot be
// asked without the module, the feature is not even defined then.
#if defined(QT_PRINTSUPPORT_LIB)
#if QT_CONFIG(printer)
#define UTTS_PRINTER
#endif
#endif


#include "Utils/LangDetect.h"
#include "Utils/Functions.h"

#include "Ocr/Ocr.h"
#include "Ocr/ScreenGrab.h"

#include "../UGlobalHotkey/uglobalhotkeys.h"


#define HK_READ		1
#define HK_READ_NOW 2
#define HK_PAUSE	3
#define HK_NEXT		4
#define HK_PREV		5
#define HK_STOP		6
#define HK_COPY		7
#define HK_OCR		8

QString CUltraTTS::STab::name()
{
	if (bReader)
		return CUltraTTS::tr("Clipboard Reader");
	QString Name = QFileInfo(fileName).fileName();
	if (Name.isEmpty())
		return CUltraTTS::tr("NewFile.txt");
	return Name;
}

CUltraTTS::CUltraTTS(QWidget *parent)
	: QMainWindow(parent)
{
	ui.setupUi(this);
// Disable menu actions for unavailable features
#ifndef UTTS_PRINTER
    ui.actionPrint->setEnabled(false);
#endif

#if !QT_CONFIG(clipboard)
    ui.actionCut->setEnabled(false);
    ui.actionCopy->setEnabled(false);
    ui.actionPaste->setEnabled(false);
#endif

	ui.actionPause->setCheckable(true);
	ui.actionPause->setEnabled(false);
	ui.actionStop->setEnabled(false);

	ui.textEdit->deleteLater();

	m_pTabs = new QTabWidget();

	ui.verticalLayout->addWidget(m_pTabs);

	m_pReadEdit = NULL;
	m_pTab = NULL;

	on_actionNew_triggered();

	m_pTabs->setTabsClosable(true);
	QTabBar* pTabBar = m_pTabs->tabBar();
	/*m_TabOffset = m_pTabs->count();
	for (int i = 0; i < m_TabOffset; i++)
		pTabBar->setTabButton(i, static_cast<QTabBar::ButtonPosition>(pTabBar->style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, 0, pTabBar)), 0);*/
	connect(pTabBar, SIGNAL(tabCloseRequested(int)), this, SLOT(on_close_tab(int)));
	connect(m_pTabs, SIGNAL(currentChanged(int)), this, SLOT(on_tab(int)));

	m_pProgress = new QLabel();
	m_pProgress->setMinimumWidth(50);
	ui.statusBar->addPermanentWidget(m_pProgress);

	m_pTime = new QLabel();
	m_pTime->setMinimumWidth(100);
	ui.statusBar->addPermanentWidget(m_pTime);
	
	m_TimePassed = 0;

	/*ui.voiceList->deleteLater();
	ui.voiceList = new CComboBoxEx();
	ui.horizontalLayout->insertWidget(1, ui.voiceList);*/


	ui.voiceList->setItemDelegate(new QItemDelegateEx());
	//QAbstractItemDelegate* x = ui.voiceList->itemDelegate();

	m_pVoices = new QStandardItemModelEx();
	ui.voiceList->setModel(m_pVoices);

	connect(ui.voiceList, SIGNAL(currentIndexChanged(int)), SLOT(on_voice_selected(int)));

	connect(ui.sliderRate, SIGNAL(valueChanged(int)), SLOT(on_rate(int)));
	connect(ui.sliderPitch, SIGNAL(valueChanged(int)), SLOT(on_pitch(int)));
	connect(ui.sliderVolume, SIGNAL(valueChanged(int)), SLOT(on_volume(int)));

	connect(ui.btnReloadSAPI, SIGNAL(clicked()), SLOT(on_reload_sapi()));

	connect(ui.chkFilter, SIGNAL(stateChanged(int)), SLOT(on_filter(int)));
	connect(m_pVoices, SIGNAL(itemChanged(QStandardItem*)), SLOT(on_filter_change(QStandardItem*)));

	m_pCfg = new QSettings(QApplication::applicationDirPath() + "/UltraTTS.ini", QSettings::IniFormat, this);

	m_SelectedVoices = m_pCfg->value("TTS_Selection").toStringList();

	m_bHold = false;

	m_bAuto = true;
	m_SectionIndex = -1;
	m_TotalLength = 0;
	m_PassedLength = 0;

	m_bGrabAndRead = false;

	m_pTTS = CTTS::NewTTS();

	CUltraTTS* that = this;
	m_pTTS->SetCallBacks([that]() {
		that->OnStop();
	}, [that](int pos, int len, int total) {
		that->OnProgress(pos, len, total);
	});

	ui.chkFilter->setCheckState((Qt::CheckState)(m_pCfg->value("TTS_Filter").toInt()));

#ifdef USE_PIPER
	// Piper's rate is a percentage of the voice's natural pace, and is kept
	// per voice (see SelectSpeaker); this is what a voice starts out with.
	m_pTTS->SetRate(m_pCfg->value("TTS_Rate", 100).toInt());
	if (CTTSPiper* pPiper = Piper())
	{
		pPiper->Configure(m_pCfg);
		connect(pPiper, SIGNAL(Error(QString)), this, SLOT(on_tts_error(QString)));
	}

	// There is nothing to rescan a registry for here; voices are downloaded,
	// so next to the reload button goes one that opens the voice manager.
	ui.btnReloadSAPI->setToolTip(tr("Reload the installed voices"));
	QPushButton* pVoices = new QPushButton(tr("Voices..."));
	pVoices->setToolTip(tr("Download and remove voices"));
	pVoices->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
	ui.horizontalLayout->insertWidget(ui.horizontalLayout->indexOf(ui.btnReloadSAPI) + 1, pVoices);
	connect(pVoices, SIGNAL(clicked()), SLOT(on_voice_manager()));

	QAction* pVoiceManager = new QAction(tr("Voice Manager..."), this);
	connect(pVoiceManager, SIGNAL(triggered()), SLOT(on_voice_manager()));
	ui.menuOptions->insertAction(ui.actionConfiguration, pVoiceManager);
#else
	m_pTTS->SetRate(m_pCfg->value("TTS_Rate", 0).toInt());
#endif
	m_pTTS->SetVolume(m_pCfg->value("TTS_Volume", 100).toInt());

	ReloadVoices();

	if (m_bAuto)
	{
		QString Lang;
#ifdef Q_OS_WIN
		const LANGID langId = GetUserDefaultUILanguage();
		WCHAR langName[1000] = { 0 };
		GetLocaleInfoW(MAKELCID(langId, SORT_DEFAULT), LOCALE_SENGLANGUAGE, langName, sizeof langName / sizeof langName[0] - 1);
		Lang = QString::fromWCharArray(langName);
#else
		Lang = QLocale::languageToString(QLocale::system().language());
#endif

		QString Speaker = SpeakerForLanguage(Lang);
		if (!Speaker.isEmpty())
			SelectSpeaker(Speaker);
	}

#ifdef USE_PIPER
	// With no voice selected the sliders would keep the ranges from the .ui
	// file, which are SAPI's.
	if (m_CurSpeaker.isEmpty())
		UpdateControls();

	if (m_Voices.empty())
		QTimer::singleShot(0, this, SLOT(on_voice_manager()));
#endif

	m_pHotkeyManager = new UGlobalHotkeys(this);
	m_pHotkeyManager->hide(); // it's a QWidget child, if shown its invisible native window covers the File menu
	connect(m_pHotkeyManager, SIGNAL(activated(size_t)), SLOT(on_hot_key(size_t)));

	m_CbAction = eNone;
	m_CbTimeOut = 0;
	m_pScreenGrab = NULL;

	//connect(QApplication::clipboard(), SIGNAL(dataChanged()), SLOT(on_clipboard())); // this fails when vnc window is open

	SetupHKs();

	QIcon Icon;
	Icon.addFile(":/images/font.png");
	m_pTrayIcon = new QSystemTrayIcon(Icon, this);
	m_pTrayIcon->setToolTip(this->windowTitle());
	connect(m_pTrayIcon, SIGNAL(activated(QSystemTrayIcon::ActivationReason)), this, SLOT(on_sys_tray(QSystemTrayIcon::ActivationReason)));

	m_pTrayMenu = new QMenu();

	QAction* pRead = new QAction(tr("&Read Clipboard"), this);
	connect(pRead, SIGNAL(triggered()), this, SLOT(on_actionRead_Clipboard_triggered()));
	m_pTrayMenu->addAction(pRead);

	QAction* pOcr = new QAction(tr("Read from &Screen (OCR)"), this);
	connect(pOcr, SIGNAL(triggered()), this, SLOT(on_read_screen()));
	m_pTrayMenu->addAction(pOcr);
	ui.menuSapi->addAction(pOcr);

	m_pTrayMenu->addSeparator();

	QAction* pExit = new QAction(tr("E&xit"), m_pTrayMenu);
	connect(pExit, SIGNAL(triggered()), this, SLOT(on_actionExit_triggered()));
	m_pTrayMenu->addAction(pExit);
	
	if(m_pCfg->value("SysTray", true).toBool())
		m_pTrayIcon->show();
	else
		m_pTrayIcon->hide();

	m_uTimerID = startTimer(250);
}

CUltraTTS::~CUltraTTS()
{
	if(m_pTrayIcon->isVisible())
		m_pTrayIcon->hide();

	killTimer(m_uTimerID);

	delete m_pTTS;
}

void CUltraTTS::on_sys_tray(QSystemTrayIcon::ActivationReason Reason)
{
	switch (Reason)
	{
	case QSystemTrayIcon::Context:
		m_pTrayMenu->popup(QCursor::pos());
		break;
	case QSystemTrayIcon::DoubleClick:
		this->show();
		this->setWindowState(this->windowState() & ~Qt::WindowMinimized | Qt::WindowActive);
		break;
	}
}

void CUltraTTS::changeEvent(QEvent *event)
{
	if (event->type() == QEvent::WindowStateChange)
	{
		if (m_pCfg->value("SysTray", true).toBool()) {
			if(!m_pTrayIcon->isVisible()) // just in case
				m_pTrayIcon->show();

			if (isMinimized() == true)
				this->hide();
		}
	}

	return QMainWindow::changeEvent(event);
}

void CUltraTTS::SetupHKs()
{
	m_pHotkeyManager->unregisterAllHotkeys();
#ifdef USE_PIPER
	m_FailedHotkeys.clear();
#endif

	SetupHK("CopyAndRead", HK_READ, "F1");
	SetupHK("CopyAndReadNow", HK_READ_NOW, "Alt+F1");
	SetupHK("PauseRead", HK_PAUSE, "Ctrl+F1");
	SetupHK("ReadNext", HK_NEXT, "Shift+Ctrl+F1");
	SetupHK("ReadPreviouse", HK_PREV, "Shift+Alt+F1");
	SetupHK("StopReading", HK_STOP, "Ctrl+Alt+F1");
	SetupHK("CopyAndAdd", HK_COPY, "Shift+F1");
	SetupHK("ScreenOcr", HK_OCR, "Meta+F1"); // Meta is the Windows key
	//SetupHK("", HK_, "Shift+Alt+Ctrl+F1");

#ifdef USE_PIPER
	// On Linux this is expected to happen: under Wayland no application can
	// grab keys, and under X11 the desktop may hold some. On Windows it means
	// another program got there first.
	if (!m_FailedHotkeys.isEmpty())
	{
#ifndef Q_OS_WIN
		if (QGuiApplication::platformName() != "xcb")
			ui.statusBar->showMessage(tr("Global hotkeys need X11. Bind \"UltraTTS --read\" and the other commands to keys in the desktop settings instead."), 20000);
		else
#endif
			ui.statusBar->showMessage(tr("Hotkeys not available, in use by another program: %1").arg(m_FailedHotkeys.join(", ")), 20000);
	}
#endif
}

void CUltraTTS::SetupHK(const QString& name, size_t id, const QString& seq)
{
	if (m_pCfg->value("UseHotKey_" + name, true).toBool())
	{
		QString HK = m_pCfg->value("HotKey_" + name, seq).toString();
		if (!HK.isEmpty())
		{
			// A key sequence the hotkey library cannot make sense of must not
			// take the application down with it.
			try {
				m_pHotkeyManager->registerHotkey(HK, id);
			}
			catch (UException&) {}

#ifdef USE_PIPER
			if (!m_pHotkeyManager->isRegistered(id))
				m_FailedHotkeys.append(HK);
#endif
		}
	}
}

void CUltraTTS::on_hot_key(size_t id)
{
	switch (id)
	{
	case HK_READ: GrabAndRead(false); break;
	case HK_READ_NOW: GrabAndRead(true); break;
	case HK_PAUSE: on_actionPause_triggered(); break;
	case HK_NEXT: PlayNext(); break;
	case HK_PREV: PlayPrev();  break;
	case HK_STOP: on_actionStop_triggered(); break;
	case HK_COPY: GrabAndInsert();  break; 
	case HK_OCR: GrabOcr(); break;
	}
}

void CUltraTTS::on_close_tab(int Index)
{
	STab* pTab = m_Tabs.takeAt(Index);
	m_pTabs->removeTab(Index);
	if (m_pReadEdit == pTab->pEdit)
		m_pReadEdit = NULL;
	pTab->pEdit->deleteLater();
	delete pTab;
	if (m_Tabs.isEmpty())
		on_actionNew_triggered();
}

void CUltraTTS::on_tab(int Index)
{
	m_pTab = Index < 0 ? NULL : m_Tabs[Index];
}

void CUltraTTS::on_reload_sapi()
{
	ReloadVoices();
}

void CUltraTTS::ReloadVoices()
{
#ifdef USE_PIPER
	m_pTTS->ClearVoices();
	m_pTTS->EnumVoices(CVoiceManagerDlg::VoicesDir(m_pCfg).toStdWString());
#ifdef USE_SAPI5
	// The SAPI 5 voices of Windows as well, if asked for. They come after
	// Piper's, which keeps Piper the choice where both have a language.
	if (m_pCfg->value("Sapi5/Enabled", false).toBool())
	{
		QStringList Stores = m_pCfg->value("TTS_Stores").toStringList();
		if (Stores.isEmpty())
		{
			Stores.append(QString::fromWCharArray(CTTSMix::Voices_OneCore));
			Stores.append(QString::fromWCharArray(CTTSMix::Voices_Speech));
			Stores.append(QString::fromWCharArray(CTTSMix::Voices_Platform));
			Stores.append(QString::fromWCharArray(CTTSMix::Voices_Cortana));
		}
		foreach(const QString& Store, Stores)
			m_pTTS->EnumVoices(Store.toStdWString());
	}
#endif
#else
	QStringList Stores = m_pCfg->value("TTS_Stores").toStringList();
	if (Stores.isEmpty())
	{
		Stores.append(QString::fromWCharArray(CTTSApi::Voices_OneCore));
		Stores.append(QString::fromWCharArray(CTTSApi::Voices_Speech));
		Stores.append(QString::fromWCharArray(CTTSApi::Voices_Platform));
		Stores.append(QString::fromWCharArray(CTTSApi::Voices_Cortana));

		m_pCfg->setValue("TTS_Stores", Stores);
	}
	m_pCfg->sync();


	m_pTTS->ClearVoices();
	foreach(const QString& Store, Stores)
		m_pTTS->EnumVoices(Store.toStdWString());
	
	if(m_pCfg->value("TTS_Sapi4", true).toBool())
		m_pTTS->EnumVoices();
#endif

	m_Voices = m_pTTS->GetVoices();

	on_filter(ui.chkFilter->checkState());
}

void CUltraTTS::on_voice_selected(int index)
{
	if (index == -1 || m_bHold)
		return;

	QStandardItem* item = m_pVoices->item(index);
	if (!item)
		return;

	index = item->data(Qt::UserRole).toInt();

	if (index == -1) {
		m_bAuto = true;
		return;
	}
	m_bAuto = false;

	SVoice* voice = m_Voices[index];

	m_pCfg->setValue(QString::fromStdWString(voice->Lang) + "_Speaker", QString::fromStdWString(voice->Name));

	SelectSpeaker(QString::fromStdWString(voice->Name));
}

//
// The voice to read a language with: the one chosen for it, and - where voices
// come and go with a download - any other voice of that language if none was
// chosen or the chosen one is no longer installed.
//
QString CUltraTTS::SpeakerForLanguage(const QString& Lang)
{
	QString Speaker = m_pCfg->value(Lang + "_Speaker", "").toString();
#ifdef USE_PIPER
	QString First;
	for (size_t i = 0; i < m_Voices.size(); i++)
	{
		QString Name = QString::fromStdWString(m_Voices[i]->Name);
		if (Name == Speaker)
			return Speaker;
		if (First.isEmpty() && QString::fromStdWString(m_Voices[i]->Lang) == Lang)
			First = Name;
	}
	Speaker = First;
#endif
	return Speaker;
}

bool CUltraTTS::SelectSpeaker(const QString& Speaker)
{
	if (!m_pTTS->SelectVoice(Speaker.toStdWString()))
		return false;

	m_CurSpeaker = Speaker;

#ifdef USE_PIPER
	// Each voice keeps its own rate and pitch: what is comfortable differs
	// from voice to voice, and all the more between languages.
	if (IsSapiVoice())
	{
		// SAPI's rate is not a percentage but a step from -10 to 10, so the
		// rate new Piper voices start with means nothing to it.
		m_pTTS->SetRate(m_pCfg->value("VoiceRate/" + Speaker, m_pCfg->value("Sapi5/Rate", m_pTTS->GetDefaultRate())).toInt());
	}
	else
	{
		m_pTTS->SetRate(m_pCfg->value("VoiceRate/" + Speaker, m_pCfg->value("TTS_Rate", 100)).toInt());
		m_pTTS->SetPitch(m_pCfg->value("VoicePitch/" + Speaker, 100).toInt());
	}
#endif

	ui.statusBar->showMessage(Speaker);

	UpdateControls();

	return true;
}

void CUltraTTS::UpdateControls()
{
	m_bHold = true;

	ui.sliderRate->setRange(m_pTTS->GetMinRate(), m_pTTS->GetMaxRate());
	ui.sliderRate->setValue(m_pTTS->GetRate());
	ui.minRate->setText(QString::number(m_pTTS->GetMinRate()));
	ui.curRate->setText(QString::number(m_pTTS->GetRate()));
	ui.maxRate->setText(QString::number(m_pTTS->GetMaxRate()));

	ui.sliderPitch->setRange(m_pTTS->GetMinPitch(), m_pTTS->GetMaxPitch());
	ui.sliderPitch->setValue(m_pTTS->GetPitch());
	ui.minPitch->setText(QString::number(m_pTTS->GetMinPitch()));
	ui.curPitch->setText(QString::number(m_pTTS->GetPitch()));
	ui.maxPitch->setText(QString::number(m_pTTS->GetMaxPitch()));
	ui.sliderPitch->setEnabled(m_pTTS->GetMinPitch() != m_pTTS->GetMaxPitch());

	ui.sliderVolume->setRange(m_pTTS->GetMinVolume(), m_pTTS->GetMaxVolume());
	ui.sliderVolume->setValue(m_pTTS->GetVolume());

	m_bHold = false;
}

void CUltraTTS::on_rate(int index)
{
	if (m_bHold)
		return;
#ifdef USE_PIPER
	// What new voices start out with, kept apart for the two kinds of voices:
	// their rates are on different scales.
	m_pCfg->setValue(IsSapiVoice() ? "Sapi5/Rate" : "TTS_Rate", index);
	if (!m_CurSpeaker.isEmpty())
		m_pCfg->setValue("VoiceRate/" + m_CurSpeaker, index);
#else
	m_pCfg->setValue("TTS_Rate", index);
#endif
	m_pTTS->SetRate(index);
	ui.curRate->setText(QString::number(m_pTTS->GetRate()));
}

void CUltraTTS::on_pitch(int index)
{
	if (m_bHold)
		return;
#ifdef USE_PIPER
	if (!m_CurSpeaker.isEmpty())
		m_pCfg->setValue("VoicePitch/" + m_CurSpeaker, index);
#endif
	m_pTTS->SetPitch(index);
	ui.curPitch->setText(QString::number(m_pTTS->GetPitch()));
}

void CUltraTTS::on_volume(int index)
{
	if (m_bHold)
		return;
	m_pCfg->setValue("TTS_Volume", index);
	m_pTTS->SetVolume(index);
	//ui.curVolume->setText(QString::number(m_pTTS->GetVolume()));
}

void CUltraTTS::on_filter(int state)
{
	m_bHold = true;

	m_pCfg->setValue("TTS_Filter", state);

	QMap<QString, QList<int> > LangMap;
	for (int i = 0; i < m_Voices.size(); i++) {
		SVoice* pVoice = m_Voices[i];

		if (state == Qt::Checked)
		{
			if (!m_SelectedVoices.contains(QString::fromStdWString(m_Voices[i]->Name)))
				continue;
		}

		LangMap[QString::fromStdWString(pVoice->Lang)].append(i);
	}
	
	m_pVoices->clear();

	QStandardItem* item = new QStandardItem(tr("Auto"));
	item->setData(-1, Qt::UserRole);
	m_pVoices->appendRow(item);

	foreach(const QString& Lang, LangMap.keys())
	{
		m_pVoices->addParentItem(Lang);
		foreach(int i, LangMap[Lang])
		{
			SVoice* pVoice = m_Voices[i];

			QString name = QString::fromStdWString(m_Voices[i]->Name);
			if (state == Qt::PartiallyChecked)
				m_pVoices->addChildItem(name, m_SelectedVoices.contains(name) ? Qt::Checked : Qt::Unchecked, i);
			else
				m_pVoices->addChildItem(name, i);
		}
	}

	/*switch(state)
	{
	case Qt::Unchecked:
		for(int i=0; i < m_Voices.size(); i++){
			QStandardItem* item = new QStandardItem(QString::fromStdWString(m_Voices[i]->Name));
			item->setData(i, Qt::UserRole);
			m_pVoices->setItem(m_pVoices->rowCount(), 0, item);
		}
		break;
	case Qt::PartiallyChecked:
		for (int i = 0; i < m_Voices.size(); i++) {
			QString name = QString::fromStdWString(m_Voices[i]->Name);
			QStandardItem* item = new QStandardItem(name);
			item->setData(i, Qt::UserRole);
			item->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
			item->setData(m_SelectedVoices.contains(name) ? Qt::Checked : Qt::Unchecked, Qt::CheckStateRole);
			m_pVoices->setItem(m_pVoices->rowCount(), 0, item);
		}
		break;
	case Qt::Checked:
		for (int i = 0; i < m_Voices.size(); i++) {
			QString name = QString::fromStdWString(m_Voices[i]->Name);
			if (m_SelectedVoices.contains(name))
			{
				QStandardItem* item = new QStandardItem(name);
				item->setData(i, Qt::UserRole);
				m_pVoices->setItem(m_pVoices->rowCount(), 0, item);
			}
		}
		break;
	}*/

	m_bHold = false;
}

void CUltraTTS::on_filter_change(QStandardItem* item)
{
	if (m_bHold)
		return;

	int index = item->data(Qt::UserRole).toInt();
	int state = item->data(Qt::CheckStateRole).toInt();

	SVoice* voice = m_Voices[index];

	QString name = QString::fromStdWString(voice->Name);
	if(state == Qt::Unchecked)
		m_SelectedVoices.removeAll(name);
	else if (!m_SelectedVoices.contains(name))
		m_SelectedVoices.append(name);

	m_pCfg->setValue("TTS_Selection", m_SelectedVoices);
}

void CUltraTTS::OnStop()
{
	if (m_SectionIndex != -1) {
		if (SpeakNext())
			return;
	}

	m_Sections.clear();

	m_pTime->setText("");
	m_pProgress->setText("100%");
	m_pTrayIcon->setToolTip(this->windowTitle());

	if (m_pReadEdit != NULL)
	{
		/*QTextCursor tmpCursor = m_pReadEdit->textCursor();
		tmpCursor.movePosition(QTextCursor::End, QTextCursor::MoveAnchor);
		m_pReadEdit->setTextCursor(tmpCursor);*/
		m_pReadEdit->setReadOnly(false);
		m_pReadEdit = NULL;
	}

	ui.actionReadAll->setEnabled(true);
	ui.actionRead->setEnabled(true);
	ui.actionPause->setEnabled(false);
	ui.actionStop->setEnabled(false);

	if (m_bGrabAndRead)
	{
		m_bGrabAndRead = false;
		GrabAndRead(true);
	}
}

QString FormatTime(quint64 Time, bool ms = false)
{
	int miliseconds = 0;
	if (ms) {
		miliseconds = Time % 1000;
		Time /= 1000;
	}
	int seconds = Time % 60;
	Time /= 60;
	int minutes = Time % 60;
	Time /= 60;
	int hours = Time % 24;
	int days = Time / 24;
	if(ms && (minutes == 0) && (hours == 0) && (days == 0))
		return QString::asprintf("%02d.%04d", seconds, miliseconds);
	if((hours == 0) && (days == 0))
		return QString::asprintf("%02d:%02d", minutes, seconds);
	if (days == 0)
		return QString::asprintf("%02d:%02d:%02d", hours, minutes, seconds);
	return QString::asprintf("%dd%02d:%02d:%02d", days, hours, minutes, seconds);
}

void CUltraTTS::OnProgress(int pos, int len, int total)
{
	double Progress = m_TotalLength ? (double)(m_PassedLength + pos) / m_TotalLength : 0;

	quint64 TimePassed = m_TimePassed + (m_pTTS->IsPaused() ? 0 : m_Timer.elapsed());
	QString TimeStr = FormatTime(TimePassed / 1000) + "/";
	if (TimePassed > 2000)
	{
		quint64 TotalTime = Progress > 0 ? (double)TimePassed / Progress : 0;
		TimeStr += FormatTime(TotalTime / 1000);
	}
	else
		TimeStr += "--:--";
	m_pTime->setText(TimeStr);

	QString ProgressStr = QString::number((int)(100 * Progress)) + "%";
	m_pProgress->setText(ProgressStr);
	m_pTrayIcon->setToolTip(this->windowTitle() + " " + ProgressStr);

	if (m_pReadEdit == edit())
	{
		m_pReadEdit->setFocus();

		pos = m_PassedLength + pos + m_SelectionOffset;
		QTextCursor tmpCursor = edit()->textCursor();
		//tmpCursor.movePosition(QTextCursor::Left, QTextCursor::MoveAnchor, pos);
		tmpCursor.setPosition(pos);
		if (len == 0) // sapi 4
		{
			QString text = edit()->toPlainText().mid(pos);
			int tmp = text.indexOf(QRegularExpression("[\\s.,:;-_+*#/?\"'§$%&{}()\\[\\]=]"));
			if(tmp != -1)
				len = tmp;
		}
		tmpCursor.setPosition(pos + len, QTextCursor::KeepAnchor);
		m_pReadEdit->setTextCursor(tmpCursor);
	}
}

void CUltraTTS::on_actionNew_triggered()
{
	STab* pTab = new STab();
	pTab->pEdit = new QTextEdit();
	connect(pTab->pEdit, SIGNAL(textChanged()), SLOT(on_text_changed()));
	
	m_Tabs.append(pTab);
	m_pTabs->addTab(pTab->pEdit, pTab->name());
	if (m_pTab == NULL)
		m_pTab = pTab; // thats teh first tab
	else
		m_pTabs->setCurrentIndex(m_pTabs->count() - 1);
}

void CUltraTTS::on_text_changed()
{
	if (m_bHold)
		return;

	if (m_pTab->bChanged == false) {
		m_pTab->bChanged = true;
		m_pTabs->setTabText(m_pTabs->currentIndex(), m_pTab->name() + " *");
	}
}

void CUltraTTS::on_actionOpen_triggered()
{
    QString fileName = QFileDialog::getOpenFileName(this, "Open the file");
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly | QFile::Text)) {
        QMessageBox::warning(this, "Warning", "Cannot open file: " + file.errorString());
        return;
    }
	m_pTab->setFileName(fileName);
	m_pTabs->setTabText(m_pTabs->currentIndex(), m_pTab->name());
    //setWindowTitle(fileName);
    QTextStream in(&file);
    QString text = in.readAll();
	m_bHold = true;
	edit()->setText(text);
	m_bHold = false;
    file.close();
	m_pTab->bChanged = false;
}

void CUltraTTS::on_actionSave_triggered()
{
    QString fileName;
    // If we don't have a filename from before, get one.
	if (m_pTab->fileName.isEmpty()) {
		fileName = QFileDialog::getSaveFileName(this, "Save");
		m_pTab->setFileName(fileName);
	}
	else
		fileName = m_pTab->fileName;
    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly | QFile::Text)) {
        QMessageBox::warning(this, "Warning", "Cannot save file: " + file.errorString());
        return;
    }
	m_pTabs->setTabText(m_pTabs->currentIndex(), m_pTab->name());
    //setWindowTitle(fileName);
    QTextStream out(&file);
    QString text = edit()->toPlainText();
    out << text;
    file.close();
	m_pTab->bChanged = false;
}

void CUltraTTS::on_actionSave_as_triggered()
{
    QString fileName = QFileDialog::getSaveFileName(this, "Save as");
    QFile file(fileName);

    if (!file.open(QFile::WriteOnly | QFile::Text)) {
        QMessageBox::warning(this, "Warning", "Cannot save file: " + file.errorString());
        return;
    }
	m_pTab->setFileName(fileName);
	m_pTabs->setTabText(m_pTabs->currentIndex(), m_pTab->name());
    //setWindowTitle(fileName);
    QTextStream out(&file);
    QString text = edit()->toPlainText();
    out << text;
    file.close();
	m_pTab->bChanged = false;
}

void CUltraTTS::on_actionPrint_triggered()
{
#ifdef UTTS_PRINTER
    QPrinter printDev;
#if QT_CONFIG(printdialog)
    QPrintDialog dialog(&printDev, this);
    if (dialog.exec() == QDialog::Rejected)
        return;
#endif // QT_CONFIG(printdialog)
	edit()->print(&printDev);
#endif // UTTS_PRINTER
}

void CUltraTTS::on_actionExit_triggered()
{
    QCoreApplication::quit();
}

void CUltraTTS::on_actionCopy_triggered()
{
	edit()->copy();
}

void CUltraTTS::on_actionCut_triggered()
{
	edit()->cut();
}

void CUltraTTS::on_actionPaste_triggered()
{
	edit()->paste();
}

void CUltraTTS::on_actionUndo_triggered()
{
	edit()->undo();
}

void CUltraTTS::on_actionRedo_triggered()
{
	edit()->redo();
}

void CUltraTTS::on_actionFont_triggered()
{
    bool fontSelected;
    QFont font = QFontDialog::getFont(&fontSelected, this);
    if (fontSelected)
		edit()->setFont(font);
}

void CUltraTTS::on_actionUnderline_triggered()
{
	edit()->setFontUnderline(ui.actionUnderline->isChecked());
}

void CUltraTTS::on_actionItalic_triggered()
{
	edit()->setFontItalic(ui.actionItalic->isChecked());
}

void CUltraTTS::on_actionBold_triggered()
{
    ui.actionBold->isChecked() ? edit()->setFontWeight(QFont::Bold) : edit()->setFontWeight(QFont::Normal);
}

void CUltraTTS::on_actionAbout_triggered()
{
	QString AboutCaption = tr(
		"<h3>About UltraTTS</h3>"
		"<p>Version %1</p>"
		"<p>" MY_COPYRIGHT_STRING "</p>"
	).arg(VERSION_STR);

	QStringList OcrEngines;
	if (COcr::HasWindows())
		OcrEngines.append(tr("Windows"));
	if (COcr::HasTesseract())
		OcrEngines.append(tr("Tesseract %1 with Leptonica").arg(COcr::Version()));

	QString AboutText = tr(
		"UltraTTS is an open source text to speech reader, licensed under the GPLv3.<br />"
		"Visit <a href=\"https://github.com/DavidXanatos/UltraTTS\">github.com/DavidXanatos/UltraTTS</a> for more information.<br />"
		"<br />"
#ifdef USE_PIPER
		"Speech: <a href=\"https://github.com/OHF-Voice/piper1-gpl\">Piper</a>, a neural text to speech engine that runs offline, "
		"with espeak-ng, Open JTalk and ONNX Runtime.<br />"
		"The licenses of the bundled software are in the <i>licenses</i> folder next to the program; "
		"each voice comes with its own, shown in the voice manager.<br />"
#else
		"Speech: Microsoft Speech API (SAPI) 4 and 5, using the voices installed on this system.<br />"
#endif
		"Language detection: Compact Language Detector (CLD)<br />"
		"Text recognition: %4<br />"
		"Global hotkeys: UGlobalHotkey<br />"
		"<br />"
		"Qt %2, %3 bit<br />"
		"Installation: %1"
	).arg(QDir::toNativeSeparators(QCoreApplication::applicationDirPath()))
	.arg(qVersion()).arg(QSysInfo::WordSize).arg(OcrEngines.isEmpty() ? tr("not available") : OcrEngines.join(", "));

	QMessageBox *msgBox = new QMessageBox(this);
	msgBox->setAttribute(Qt::WA_DeleteOnClose);
	msgBox->setWindowTitle(tr("About UltraTTS"));
	msgBox->setText(AboutCaption);
	msgBox->setInformativeText(AboutText);

	// The icon is an .ico; without Qt's ico plugin the box simply has none.
	QPixmap pix = QIcon(":/UltraTTS.ico").pixmap(64, 64);
	if (!pix.isNull())
		msgBox->setIconPixmap(pix);

	msgBox->exec();
}

void CUltraTTS::on_actionAboutQt_triggered()
{
	QMessageBox::aboutQt(this);
}

void CUltraTTS::on_actionReadAll_triggered()
{
	QString text = edit()->toPlainText();
	m_SelectionOffset = 0;
	m_pReadEdit = edit();
	m_pReadEdit->setReadOnly(true);
	Speak(text, false);
}

void CUltraTTS::on_actionRead_triggered()
{
	QTextCursor cursor = edit()->textCursor();
	int start = cursor.selectionStart();
	int end = cursor.selectionEnd();

	QString text = edit()->toPlainText();
	m_SelectionOffset = start;
	if (end > start)
		text = text.mid(start, end - start);
	else
		text = text.mid(start);
	m_pReadEdit = edit();
	m_pReadEdit->setReadOnly(true);
	Speak(text, false);
}

void CUltraTTS::on_actionPause_triggered()
{
	m_pTTS->Pause();
	ui.actionPause->setChecked(m_pTTS->IsPaused());
	if (m_pTTS->IsPaused())
		m_TimePassed += m_Timer.elapsed();
	else
		m_Timer.start();
}

void CUltraTTS::on_actionStop_triggered()
{
	Stop();
}

void CUltraTTS::on_actionRead_Clipboard_triggered()
{
	QString text = QApplication::clipboard()->text();
	ReadCB(text, false);
}

void CUltraTTS::GrabCB(ECbAction CbAction)
{
#ifndef Q_OS_WIN
	//
	// X11 makes selected text available as it is selected - the "primary
	// selection", what a middle click pastes. So there is nothing to copy:
	// no Ctrl+C sent to whatever has the focus, and the clipboard is left
	// alone. That matters more here than on Windows, because in a terminal
	// Ctrl+C does not copy, it interrupts the running program.
	//
	// The Windows way remains available as an option, for the few programs
	// that do not maintain a primary selection.
	//
	if (!m_pCfg->value("GrabWithCtrlC", false).toBool() || !CanSendCtrlC())
	{
		QString text = QApplication::clipboard()->text(QClipboard::Selection);
		if (text.trimmed().isEmpty())
			ui.statusBar->showMessage(tr("No text is selected"), 3000);
		else
			ProcessGrabbed(text, CbAction);
		return;
	}
#endif

	m_CbTimeOut = QDateTime::currentDateTime().toSecsSinceEpoch() + 3;

	m_old_text = QApplication::clipboard()->text();
	QApplication::clipboard()->clear();

	m_CbAction = CbAction;

	//QTimer::singleShot(500, this, SLOT(on_send_ctrl()));
}

void CUltraTTS::on_send_ctrl()
{
	//SendCtrlC();
}

void CUltraTTS::on_clipboard()
{
	if (m_CbAction == eNone)
		return;

	QString text = QApplication::clipboard()->text();
	if (text.isEmpty())
		return;

	m_CbTimeOut = 0;

	ECbAction CbAction = m_CbAction;
	m_CbAction = eNone;
	ProcessGrabbed(text, CbAction);

	QApplication::clipboard()->setText(m_old_text);
}

void CUltraTTS::ProcessGrabbed(QString& text, ECbAction CbAction)
{
	if(m_pCfg->value("PlaySound", true).toBool())
		QApplication::beep();

	switch (CbAction)
	{
	case eReadNow:
	case eRead:
		ReadCB(text, CbAction == eReadNow);
		break;
	case eInsert:
		InsertCB(text);
		break;
	default:
		break;
	}
}

void CUltraTTS::GrabAndInsert()
{
	GrabCB(eInsert);
}

void CUltraTTS::ShowNotice(const QString& Message)
{
	ui.statusBar->showMessage(Message, 15000);
	if (!isVisible() && m_pTrayIcon->isVisible())
		m_pTrayIcon->showMessage(windowTitle(), Message, QSystemTrayIcon::Warning);
}

//
// Screen OCR - for text that cannot be selected: in a picture, a video, a
// game, a PDF that is a scan. The screen freezes, a rectangle is dragged
// around the text, and what is recognized in it is read like text grabbed
// with the "Copy and read" hotkey: queued after what is being read.
//
void CUltraTTS::GrabOcr()
{
	if (m_pScreenGrab)
		return; // already picking

	// A modal dialog keeps every other window of ours from getting input -
	// the selection too, which would then sit on the screen with no way out.
	if (QApplication::activeModalWidget())
	{
		ShowNotice(tr("Close the open dialog before reading from the screen"));
		return;
	}

	if (COcr::Engine(m_pCfg) == COcr::eNone)
	{
#ifdef _WIN32
		ShowNotice(tr("Reading from the screen needs the text recognition of Windows 10 or newer"));
#else
		ShowNotice(tr("This build has no text recognition"));
#endif
		return;
	}

	m_pScreenGrab = new CScreenGrab(this);
	connect(m_pScreenGrab, SIGNAL(Grabbed(const QImage&, qreal)), this, SLOT(on_screen_grabbed(const QImage&, qreal)));
	connect(m_pScreenGrab, SIGNAL(Canceled()), this, SLOT(on_screen_canceled()));
	if (!m_pScreenGrab->Start())
	{
		on_screen_canceled();
		ShowNotice(tr("The screen could not be captured"));
	}
}

// From the menu: wait for the menu to be gone from the screen first.
void CUltraTTS::on_read_screen()
{
	QTimer::singleShot(300, this, SLOT(GrabOcr()));
}

void CUltraTTS::on_screen_canceled()
{
	if (m_pScreenGrab)
		m_pScreenGrab->deleteLater();
	m_pScreenGrab = NULL;
}

void CUltraTTS::on_screen_grabbed(const QImage& Image, qreal Scale)
{
	on_screen_canceled();

	ui.statusBar->showMessage(tr("Recognizing text..."));

	COcr* pOcr = new COcr(Image, Scale, m_pCfg, this);
	connect(pOcr, SIGNAL(Done(const QString&, const QString&)), this, SLOT(on_ocr_done(const QString&, const QString&)));
	connect(pOcr, SIGNAL(finished()), pOcr, SLOT(deleteLater()));
	pOcr->start();
}

void CUltraTTS::on_ocr_done(const QString& Text, const QString& Error)
{
	ui.statusBar->clearMessage();

	if (!Error.isEmpty())
	{
		ShowNotice(Error);
		return;
	}

	QString text = Text;
	if (text.trimmed().isEmpty())
	{
		ShowNotice(tr("No text found in the selected area"));
		return;
	}

	if (m_pCfg->value("Ocr/ToClipboard", false).toBool())
		QApplication::clipboard()->setText(text);

	ProcessGrabbed(text, eRead);
}

QString CUltraTTS::InsertCB(QString& text, bool bClear)
{	
	m_bHold = true;
	//edit()->setText(text);

	QTextDocument *doc = edit()->document();
	QTextCursor curs(doc);
	if (bClear)
		curs.select(QTextCursor::Document);
	else
	{
		text = "\n\n" + text;
		curs.movePosition(QTextCursor::End);
	}
	//curs.removeSelectedText();
	curs.insertText(text);

	m_bHold = false;
	m_pTab->bChanged = false;

	return text;
}

void CUltraTTS::ReadCB(QString& text, bool bNow)
{
	// Get CB reader tab
	if (!m_pTab->bReader) {
		int FoundIndex = -1;
		for(int i = 0; i < m_Tabs.size(); i++)
		{
			if (m_Tabs[i]->bReader)
			{
				FoundIndex = i;
				break;
			}
		}

		if (FoundIndex != -1)
			m_pTabs->setCurrentIndex(FoundIndex);
		else
		{
			if (!m_pTab->fileName.isEmpty() || !m_pTab->pEdit->toPlainText().isEmpty())
				on_actionNew_triggered();

			m_pTab->bReader = true;
			m_pTabs->setTabText(m_pTabs->currentIndex(), m_pTab->name());
		}
	}
	//

	if (m_Sections.isEmpty())
		bNow = true;

	InsertCB(text, bNow);

	m_SelectionOffset = 0;
	m_pReadEdit = edit();
	m_pReadEdit->setReadOnly(true);
	Speak(text, !bNow);
}

void CUltraTTS::Speak(const QString& String, bool bAdd)
{
	ui.actionReadAll->setEnabled(false);
	ui.actionRead->setEnabled(false);
	ui.actionPause->setEnabled(true);
	ui.actionStop->setEnabled(true);

	if (!bAdd)
		m_Sections.clear();
	
	STextSection Section;
	Section.Delay = bAdd ? m_pCfg->value("SectionDelay", 750).toInt() : 0;

	if (!m_bAuto)
	{
		Section.Text = String;
		Section.Lang = "Unknown";
		m_Sections.append(Section);
	}
	else
	{
		QStringList StringList;
		for (int Pos = 0;;)
		{
			int Sep = String.indexOf(QRegularExpression("[.!?\\r\\n]{1}"), Pos);
			if (Sep != -1)
			{
				Sep++;
				StringList.append(String.mid(Pos, Sep - Pos));
				Pos = Sep;
			}
			else
			{
				StringList.append(String.mid(Pos));
				break;
			}
		}

		Section.Text = "";
		Section.Lang = "Unknown";
		m_Sections.append(Section);

		int LangHint = 0;

		foreach(QString Text, StringList)
		{
			QPair<QString, int> Lang = DetectLanguage(Text, &LangHint);
			if (Lang.first != "Unknown" && Lang.first != m_Sections.last().Lang)
			{
				if (m_Sections.last().Lang == "Unknown")
					m_Sections.last().Lang = Lang.first;
				else if (Text.length() > 50) {
					Section.Text = "";
					Section.Lang = Lang.first;
					Section.Delay = 0;
					m_Sections.append(Section);
				}
			}
			m_Sections.last().Text += Text;
		}
	}

	if (bAdd)
	{
		m_TotalLength += String.length();
	}
	else
	{
		m_SectionIndex = -1;

		m_TotalLength = String.length();
		m_PassedLength = 0;

		m_Timer.start();
		m_TimePassed = 0;

		SpeakNext();
	}
}

bool CUltraTTS::SpeakNext()
{
	if(m_SectionIndex >= 0 && m_SectionIndex < m_Sections.length())
		m_PassedLength += m_Sections[m_SectionIndex].Text.length();

	if (++m_SectionIndex >= m_Sections.size())
		return false;
	
	QTimer::singleShot(m_Sections[m_SectionIndex].Delay, this, SLOT(on_speak_next()));
	
	return true;
}

void CUltraTTS::on_speak_next()
{
	if (m_Sections.isEmpty())
		return;

	// Stopped while waiting out the delay between two sections.
	if (m_SectionIndex < 0 || m_SectionIndex >= m_Sections.size())
	{
		OnStop();
		return;
	}

	QString Speaker = SpeakerForLanguage(m_Sections[m_SectionIndex].Lang);
	if (!Speaker.isEmpty())
		SelectSpeaker(Speaker);

	if (!m_pTTS->Speak(m_Sections[m_SectionIndex].Text.toStdWString()))
		OnStop();
}

void CUltraTTS::PlayNext()
{
	m_pTTS->Stop();
}

void CUltraTTS::PlayPrev()
{
	if (m_SectionIndex > 0)
		m_SectionIndex--;
	m_pTTS->Stop();
}

void CUltraTTS::Stop()
{
	m_SectionIndex = -1;
	m_pTTS->Stop();
}

void CUltraTTS::GrabAndRead(bool bNow)
{
	if (bNow && m_pTTS->IsSpeaking())
	{
		m_bGrabAndRead = true;
		Stop();
		return;
	}

	GrabCB(bNow ? eReadNow : eRead);
}

void CUltraTTS::on_actionConfiguration_triggered()
{
#ifdef USE_SAPI5
	bool bSapi5 = m_pCfg->value("Sapi5/Enabled", false).toBool();
#endif

	COptionsDlg dlg(m_pCfg);
	if (dlg.exec() == QDialog::Accepted) {
		SetupHKs();

#ifdef USE_PIPER
		if (CTTSPiper* pPiper = Piper())
			pPiper->Configure(m_pCfg);
#endif

#ifdef USE_SAPI5
		// The SAPI voices were turned on or off: the list of voices changes.
		if (bSapi5 != m_pCfg->value("Sapi5/Enabled", false).toBool())
		{
			QString Speaker = m_CurSpeaker;
			Stop();
			ReloadVoices();
			if (Speaker.isEmpty() || !SelectSpeaker(Speaker))
			{
				m_CurSpeaker.clear();
				UpdateControls();
			}
		}
#endif

		if (m_pCfg->value("SysTray", true).toBool()) {
			if (!m_pTrayIcon->isVisible())
				m_pTrayIcon->show();
		}
		else {
			if (m_pTrayIcon->isVisible())
				m_pTrayIcon->hide();
		}
	}
}

#ifdef USE_PIPER

CTTSPiper* CUltraTTS::Piper()
{
#ifdef USE_SAPI5
	if (CTTSMix* pMix = dynamic_cast<CTTSMix*>(m_pTTS))
		return pMix->Piper();
#endif
	return dynamic_cast<CTTSPiper*>(m_pTTS);
}

bool CUltraTTS::IsSapiVoice()
{
#ifdef USE_SAPI5
	if (CTTSMix* pMix = dynamic_cast<CTTSMix*>(m_pTTS))
		return pMix->IsSapi();
#endif
	return false;
}

void CUltraTTS::on_voice_manager()
{
	QString Speaker = m_CurSpeaker;

	CVoiceManagerDlg dlg(m_pCfg, this);
	connect(&dlg, SIGNAL(TestVoice(QString, QString)), this, SLOT(on_test_voice(QString, QString)));
	dlg.exec();

	// A voice tried out in the dialog should not stay selected behind the
	// back of the voice list.
	Stop();
	ReloadVoices();
	if (!Speaker.isEmpty())
		SelectSpeaker(Speaker);
	if (m_CurSpeaker.isEmpty() || !m_pTTS->SelectVoice(m_CurSpeaker.toStdWString()))
	{
		m_CurSpeaker.clear();
		QString Auto = SpeakerForLanguage(QLocale::languageToString(QLocale::system().language()));
		if (!Auto.isEmpty())
			SelectSpeaker(Auto);
	}
}

void CUltraTTS::on_test_voice(const QString& Voice, const QString& Text)
{
	Stop();
	ReloadVoices();
	if (!SelectSpeaker(Voice))
		return;
	m_pTTS->Speak(Text.toStdWString());
}

void CUltraTTS::on_tts_error(const QString& Message)
{
	ui.statusBar->showMessage(Message, 15000);
	if (!isVisible() && m_pTrayIcon->isVisible())
		m_pTrayIcon->showMessage(windowTitle(), Message, QSystemTrayIcon::Warning);
}

// What "UltraTTS --<command>" asks the running instance to do; see RemoteControl.
void CUltraTTS::on_remote_command(const QString& Command)
{
	if (Command == "read")
		GrabAndRead(false);
	else if (Command == "read-now")
		GrabAndRead(true);
	else if (Command == "add")
		GrabAndInsert();
	else if (Command == "pause")
		on_actionPause_triggered();
	else if (Command == "next")
		PlayNext();
	else if (Command == "prev")
		PlayPrev();
	else if (Command == "stop")
		on_actionStop_triggered();
	else if (Command == "clipboard")
		on_actionRead_Clipboard_triggered();
	else if (Command == "ocr")
		GrabOcr();
	else if (Command == "voices")
		on_voice_manager();
	else if (Command.startsWith("speak:"))
	{
		QString text = Command.mid(6);
		if (!text.trimmed().isEmpty())
			ReadCB(text, true);
	}
	else if (Command == "show")
	{
		show();
		setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
		raise();
		activateWindow();
	}
}

#endif

void CUltraTTS::Process()
{
	if (m_CbAction != eNone)
	{
		if (m_CbTimeOut >= QDateTime::currentDateTime().toSecsSinceEpoch())
		{
			SendCtrlC();

			on_clipboard();
		}
		else
		{
			m_CbTimeOut = 0;
			m_CbAction = eNone;

			QApplication::clipboard()->setText(m_old_text);
		}
	}
}