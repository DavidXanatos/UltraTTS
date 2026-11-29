#pragma once
#include <qdialog.h>
#include "ui_Options.h"

class COptionsDlg : public QDialog
{
	Q_OBJECT
public:
	COptionsDlg(QSettings*	pCfg, QWidget *parent = nullptr, Qt::WindowFlags f = Qt::WindowFlags());
	virtual ~COptionsDlg();

private slots:
	void onApply();
	void onOcrEngine(int Index);
	void onOcrLanguages();

private:
	Ui::OptionsDlg ui;

protected:
	QSettings*	m_pCfg;

	// Screen OCR. Which of these exist depends on the engines the build has.
	class QCheckBox*		m_pChkOcr;
	class QKeySequenceEdit*	m_pKseOcr;
	class QComboBox*		m_pOcrEngine;
	class QLabel*			m_pOcrLangLabel;
	class QComboBox*		m_pOcrWinLang;
	class QPushButton*		m_pOcrTessLangs;
	class QCheckBox*		m_pOcrClipboard;

#ifdef USE_PIPER
	class QCheckBox* m_pCtrlC;
	class QCheckBox* m_pSapi5;
	class QCheckBox* m_pWords;
	class QSpinBox*	m_pModelSpeed;
#endif
};

