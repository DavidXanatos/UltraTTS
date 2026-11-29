#include "stdafx.h"
#include "OptionsDlg.h"
#include "Utils/Functions.h"
#include "Ocr/Ocr.h"
#ifdef USE_TESSERACT
#include "Ocr/OcrLangDlg.h"
#endif


COptionsDlg::COptionsDlg(QSettings*	pCfg, QWidget *parent, Qt::WindowFlags f)
: QDialog(parent, f)
{
	m_pCfg = pCfg;

	ui.setupUi(this);

	connect(ui.okButton, SIGNAL(clicked()), SLOT(onApply()));

	ui.chkCopy->setChecked(m_pCfg->value("UseHotKey_CopyAndRead", true).toBool());
	ui.kseCopy->setKeySequence(QKeySequence(m_pCfg->value("HotKey_CopyAndRead", "F1").toString()));
	ui.chkNow->setChecked(m_pCfg->value("UseHotKey_CopyAndReadNow", true).toBool());
	ui.kseNow->setKeySequence(QKeySequence(m_pCfg->value("HotKey_CopyAndReadNow", "Alt+F1").toString()));
	ui.chkPause->setChecked(m_pCfg->value("UseHotKey_PauseRead", true).toBool());
	ui.ksePause->setKeySequence(QKeySequence(m_pCfg->value("HotKey_PauseRead", "Ctrl+F1").toString()));
	ui.chkNext->setChecked(m_pCfg->value("UseHotKey_ReadNext", true).toBool());
	ui.kseNext->setKeySequence(QKeySequence(m_pCfg->value("HotKey_ReadNext", "Shift+Ctrl+F1").toString()));
	ui.chkPrev->setChecked(m_pCfg->value("UseHotKey_ReadPreviouse", true).toBool());
	ui.ksePrev->setKeySequence(QKeySequence(m_pCfg->value("HotKey_ReadPreviouse", "Shift+Alt+F1").toString()));
	ui.chkStop->setChecked(m_pCfg->value("UseHotKey_StopReading", true).toBool());
	ui.kseStop->setKeySequence(QKeySequence(m_pCfg->value("HotKey_StopReading", "Ctrl+Alt+F1").toString()));
	ui.chkAdd->setChecked(m_pCfg->value("UseHotKey_CopyAndAdd", true).toBool());
	ui.kseAdd->setKeySequence(QKeySequence(m_pCfg->value("HotKey_CopyAndAdd", "Shift+F1").toString()));

	ui.chkBeep->setChecked(m_pCfg->value("PlaySound", true).toBool());
	ui.chkSysTray->setChecked(m_pCfg->value("SysTray", true).toBool());
	ui.editDelay->setText(QString::number(m_pCfg->value("SectionDelay", 750).toInt()));

	ui.editDelay->setValidator(new QIntValidator(0, 10000, this));

#ifdef USE_PIPER
	//
	// The settings of the Piper builds are added here rather than in the .ui
	// file, which is shared with the SAPI build and laid out with fixed
	// positions. They go into the free space below "Other".
	//
#ifdef Q_OS_WIN
	QGroupBox* pBox = new QGroupBox(tr("Piper"), this);
#else
	QGroupBox* pBox = new QGroupBox(tr("Linux"), this);
#endif
	pBox->setGeometry(360, 105, 191, 105);

	// How the selected text is fetched is a choice only where there is an X11
	// selection to take it from; on Windows it is always Ctrl+C.
	m_pCtrlC = nullptr;
#ifndef Q_OS_WIN
	m_pCtrlC = new QCheckBox(tr("Copy with Ctrl+C"), pBox);
	m_pCtrlC->setGeometry(10, 20, 175, 20);
	m_pCtrlC->setToolTip(tr("By default the selected text is taken from the X11 selection, without copying anything.\n"
		"Check this to send Ctrl+C instead, as on Windows, for programs whose selection is not picked up.\n"
		"Careful: in a terminal Ctrl+C interrupts the running program."));
	m_pCtrlC->setChecked(m_pCfg->value("GrabWithCtrlC", false).toBool());
	if (!CanSendCtrlC())
	{
		m_pCtrlC->setEnabled(false);
		m_pCtrlC->setToolTip(tr("Needs an X11 session and the XTest library (libXtst)."));
	}
#endif

	m_pSapi5 = nullptr;
#ifdef USE_SAPI5
	m_pSapi5 = new QCheckBox(tr("SAPI 5 voices too"), pBox);
	m_pSapi5->setGeometry(10, 20, 175, 20);
	m_pSapi5->setToolTip(tr("Also offer the voices installed in Windows (SAPI 5), next to the Piper voices.\n"
		"They have a rate of their own, from -10 to 10, and no pitch."));
	m_pSapi5->setChecked(m_pCfg->value("Sapi5/Enabled", false).toBool());
#endif

	m_pWords = new QCheckBox(tr("Highlight words"), pBox);
	m_pWords->setGeometry(10, 44, 175, 20);
	m_pWords->setToolTip(tr("Highlight the word being read instead of the sentence.\n"
		"Piper does not report word positions, so the word is estimated and may be off by one or two."));
	m_pWords->setChecked(m_pCfg->value("Piper/WordHighlight", false).toBool());

	QLabel* pLabel = new QLabel(tr("Voice speed limit"), pBox);
	pLabel->setGeometry(10, 72, 110, 20);
	m_pModelSpeed = new QSpinBox(pBox);
	m_pModelSpeed->setGeometry(118, 70, 63, 24);
	m_pModelSpeed->setRange(100, 300);
	m_pModelSpeed->setSingleStep(10);
	m_pModelSpeed->setSuffix("%");
	m_pModelSpeed->setValue(qRound(m_pCfg->value("Piper/MaxModelSpeed", 1.5).toDouble() * 100));
	QString Tip = tr("Up to this rate the voice itself speaks faster; beyond it the audio is sped up instead.\n"
		"Lower it if fast speech sounds slurred, raise it if it sounds choppy.");
	pLabel->setToolTip(Tip);
	m_pModelSpeed->setToolTip(Tip);
#endif

	//
	// Screen OCR. Added here like the Piper settings, and for the same reason:
	// what there is to set differs from build to build.
	//
	// The hotkey goes below the other hotkeys.
	//
	ui.groupBox->resize(ui.groupBox->width(), 261);

	m_pChkOcr = new QCheckBox(tr("Read screen (OCR)"), ui.groupBox);
	m_pChkOcr->setGeometry(10, 230, 151, 17);
	m_pChkOcr->setToolTip(tr("Drag a rectangle around text on the screen that cannot be selected - in a picture, a video, a scan - and have it read."));
	m_pChkOcr->setChecked(m_pCfg->value("UseHotKey_ScreenOcr", true).toBool());
	m_pKseOcr = new QKeySequenceEdit(ui.groupBox);
	m_pKseOcr->setGeometry(160, 230, 131, 20);
	m_pKseOcr->setKeySequence(QKeySequence(m_pCfg->value("HotKey_ScreenOcr", "Meta+F1").toString()));
	QToolButton* pClrOcr = new QToolButton(ui.groupBox);
	pClrOcr->setGeometry(300, 230, 25, 19);
	pClrOcr->setText("X");
	connect(pClrOcr, SIGNAL(clicked()), m_pKseOcr, SLOT(clear()));

	//
	// The engine and its language go into a box in the right column, below
	// what is there already.
	//
	m_pOcrEngine = nullptr;
	m_pOcrLangLabel = nullptr;
	m_pOcrWinLang = nullptr;
	m_pOcrTessLangs = nullptr;
	m_pOcrClipboard = nullptr;

#ifdef USE_PIPER
	int Top = 215;
#else
	int Top = 105;
#endif
	bool bWindows = COcr::HasWindows();
	bool bTesseract = COcr::HasTesseract();

	QGroupBox* pOcrBox = new QGroupBox(tr("Screen OCR"), this);
	int y = 20;

	if (!bWindows && !bTesseract)
	{
#ifdef _WIN32
		QLabel* pNone = new QLabel(tr("Needs the text recognition of Windows 10 or newer."), pOcrBox);
#else
		QLabel* pNone = new QLabel(tr("Not available in this build."), pOcrBox);
#endif
		pNone->setWordWrap(true);
		pNone->setGeometry(10, y, 171, 34);
		y += 38;
		m_pChkOcr->setEnabled(false);
		m_pKseOcr->setEnabled(false);
		pClrOcr->setEnabled(false);
	}
	else
	{
		// A choice only where there are two to choose from. On a Windows
		// without OCR of its own it shows what is used, and why.
		if (bTesseract)
		{
			QLabel* pLabel = new QLabel(tr("Engine"), pOcrBox);
			pLabel->setGeometry(10, y, 60, 20);
			m_pOcrEngine = new QComboBox(pOcrBox);
			m_pOcrEngine->setGeometry(70, y - 1, 111, 22);
			if (bWindows)
				m_pOcrEngine->addItem(tr("Windows"), "windows");
			m_pOcrEngine->addItem(tr("Tesseract"), "tesseract");
			m_pOcrEngine->setCurrentIndex(COcr::Engine(m_pCfg) == COcr::eTesseract ? m_pOcrEngine->count() - 1 : 0);
#ifdef _WIN32
			if (!bWindows)
			{
				m_pOcrEngine->setEnabled(false);
				m_pOcrEngine->setToolTip(tr("This Windows has no text recognition of its own - that came with Windows 10."));
			}
			else
				m_pOcrEngine->setToolTip(tr("Windows: the text recognition built into Windows, for the languages installed in Windows.\n"
					"Tesseract: comes with UltraTTS; its languages are downloaded here."));
#endif
			y += 27;
		}

		m_pOcrLangLabel = new QLabel(tr("Language"), pOcrBox);
		m_pOcrLangLabel->setGeometry(10, y, 60, 20);
		if (bWindows)
		{
			m_pOcrWinLang = new QComboBox(pOcrBox);
			m_pOcrWinLang->setGeometry(70, y - 1, 111, 22);
			m_pOcrWinLang->setToolTip(tr("The language Windows recognizes. Automatic takes the first of your Windows languages that has text recognition.\n"
				"More languages come with the language packs of Windows: Settings > Time & language."));
			m_pOcrWinLang->addItem(tr("Automatic"), "");
			QString Current = m_pCfg->value("Ocr/WinLanguage").toString();
			typedef QPair<QString, QString> TLang;
			foreach(const TLang& Lang, COcr::WinLanguages())
			{
				m_pOcrWinLang->addItem(Lang.second, Lang.first);
				if (Lang.first.compare(Current, Qt::CaseInsensitive) == 0)
					m_pOcrWinLang->setCurrentIndex(m_pOcrWinLang->count() - 1);
			}
		}
		if (bTesseract)
		{
			m_pOcrTessLangs = new QPushButton(tr("Choose..."), pOcrBox);
			m_pOcrTessLangs->setGeometry(70, y - 2, 111, 24);
			m_pOcrTessLangs->setToolTip(tr("Choose the languages Tesseract recognizes, and download more."));
			connect(m_pOcrTessLangs, SIGNAL(clicked()), this, SLOT(onOcrLanguages()));
		}
		y += 27;

		m_pOcrClipboard = new QCheckBox(tr("Copy text to clipboard"), pOcrBox);
		m_pOcrClipboard->setGeometry(10, y, 171, 20);
		m_pOcrClipboard->setToolTip(tr("Also put the recognized text on the clipboard."));
		m_pOcrClipboard->setChecked(m_pCfg->value("Ocr/ToClipboard", false).toBool());
		y += 24;

		if (m_pOcrEngine)
		{
			connect(m_pOcrEngine, SIGNAL(currentIndexChanged(int)), this, SLOT(onOcrEngine(int)));
			onOcrEngine(m_pOcrEngine->currentIndex());
		}
	}

	pOcrBox->setGeometry(360, Top, 191, y + 6);

	// The dialog grows by what was added, and the buttons move down with it.
	int Bottom = qMax(ui.groupBox->geometry().bottom(), pOcrBox->geometry().bottom()) + 10;
	ui.okButton->move(ui.okButton->x(), Bottom);
	ui.cancelButton->move(ui.cancelButton->x(), Bottom);
	setFixedSize(width(), Bottom + ui.okButton->height() + 11);
}

// The language is a list to pick from for Windows, a dialog for Tesseract.
void COptionsDlg::onOcrEngine(int Index)
{
	bool bTesseract = m_pOcrEngine && m_pOcrEngine->itemData(Index).toString() == "tesseract";
	if (m_pOcrWinLang)
		m_pOcrWinLang->setVisible(!bTesseract);
	if (m_pOcrTessLangs)
		m_pOcrTessLangs->setVisible(bTesseract);
	if (m_pOcrLangLabel)
		m_pOcrLangLabel->setText(bTesseract ? tr("Languages") : tr("Language"));
}

void COptionsDlg::onOcrLanguages()
{
#ifdef USE_TESSERACT
	COcrLangDlg dlg(m_pCfg, this);
	dlg.exec();
#endif
}


COptionsDlg::~COptionsDlg()
{
}

void COptionsDlg::onApply()
{
	m_pCfg->setValue("UseHotKey_CopyAndRead", ui.chkCopy->isChecked());
	m_pCfg->setValue("HotKey_CopyAndRead", ui.kseCopy->keySequence().toString());
	m_pCfg->setValue("UseHotKey_CopyAndReadNow", ui.chkNow->isChecked());
	m_pCfg->setValue("HotKey_CopyAndReadNow", ui.kseNow->keySequence().toString());
	m_pCfg->setValue("UseHotKey_PauseRead", ui.chkPause->isChecked());
	m_pCfg->setValue("HotKey_PauseRead", ui.ksePause->keySequence().toString());
	m_pCfg->setValue("UseHotKey_ReadNext", ui.chkNext->isChecked());
	m_pCfg->setValue("HotKey_ReadNext", ui.kseNext->keySequence().toString());
	m_pCfg->setValue("UseHotKey_ReadPreviouse", ui.chkPrev->isChecked());
	m_pCfg->setValue("HotKey_ReadPreviouse", ui.ksePrev->keySequence().toString());
	m_pCfg->setValue("UseHotKey_StopReading", ui.chkStop->isChecked());
	m_pCfg->setValue("HotKey_StopReading", ui.kseStop->keySequence().toString());
	m_pCfg->setValue("UseHotKey_CopyAndAdd", ui.chkAdd->isChecked());
	m_pCfg->setValue("HotKey_CopyAndAdd", ui.kseAdd->keySequence().toString());

	m_pCfg->setValue("PlaySound", ui.chkBeep->isChecked());
	m_pCfg->setValue("SysTray", ui.chkSysTray->isChecked());
	m_pCfg->setValue("SectionDelay", ui.editDelay->text().toInt());

	m_pCfg->setValue("UseHotKey_ScreenOcr", m_pChkOcr->isChecked());
	m_pCfg->setValue("HotKey_ScreenOcr", m_pKseOcr->keySequence().toString());
	if (m_pOcrEngine && m_pOcrEngine->isEnabled())
		m_pCfg->setValue("Ocr/Engine", m_pOcrEngine->currentData().toString());
	if (m_pOcrWinLang)
		m_pCfg->setValue("Ocr/WinLanguage", m_pOcrWinLang->currentData().toString());
	if (m_pOcrClipboard)
		m_pCfg->setValue("Ocr/ToClipboard", m_pOcrClipboard->isChecked());

#ifdef USE_PIPER
	if (m_pCtrlC)
		m_pCfg->setValue("GrabWithCtrlC", m_pCtrlC->isChecked());
	if (m_pSapi5)
		m_pCfg->setValue("Sapi5/Enabled", m_pSapi5->isChecked());
	m_pCfg->setValue("Piper/WordHighlight", m_pWords->isChecked());
	m_pCfg->setValue("Piper/MaxModelSpeed", m_pModelSpeed->value() / 100.0);
#endif
}
