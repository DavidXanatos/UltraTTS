#include "stdafx.h"
#include "OptionsDlg.h"
#include "Utils/Functions.h"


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

#ifdef USE_PIPER
	if (m_pCtrlC)
		m_pCfg->setValue("GrabWithCtrlC", m_pCtrlC->isChecked());
	m_pCfg->setValue("Piper/WordHighlight", m_pWords->isChecked());
	m_pCfg->setValue("Piper/MaxModelSpeed", m_pModelSpeed->value() / 100.0);
#endif
}
