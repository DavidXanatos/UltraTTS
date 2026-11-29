#pragma once

#include <QImage>
#include <QPair>
#include <QStringList>
#include <QThread>

class QSettings;

//
// Text recognition of a piece of the screen. One COcr is one recognition, run
// on a thread of its own: create it with the image, connect Done, start().
//
// Two engines, see OcrEngines.h:
//
//   Windows     what Windows 10 and newer have built in. Windows builds only.
//   Tesseract   from 3rdparty/, where it is compiled in (USE_TESSERACT): the
//               64-bit Windows build, where it is the alternative - and the
//               only one on a Windows without OCR of its own -, and Linux.
//
// Settings (UltraTTS.ini):
//
//   Ocr/Engine           "windows" or "tesseract"; where both exist
//   Ocr/WinLanguage      language tag for the Windows engine, empty: automatic
//   Ocr/TessLanguages    Tesseract languages, "eng+deu"; empty: all installed
//   Ocr/TessDataDir      where the *.traineddata are; default tessdata/ next
//                        to the program
//   Ocr/ToClipboard      also put the recognized text on the clipboard
//
class COcr : public QThread
{
	Q_OBJECT

public:
	enum EEngine
	{
		eNone = 0,
		eWindows,
		eTesseract
	};

	// What this build and this system have.
	static bool HasWindows();
	static bool HasTesseract();

	// The engine to use: the configured one if it is there, else the other.
	static EEngine Engine(QSettings* pCfg);

	// Windows engine: the languages it has, as (tag, name).
	static QList<QPair<QString, QString> > WinLanguages();

	// Tesseract: where its language data is, which languages are there, and
	// which of them are to be used.
	static QString TessDataDir(QSettings* pCfg);
	static QStringList TessInstalled(QSettings* pCfg);
	static QStringList TessLanguages(QSettings* pCfg);

	static QString Version();

	// Scale is how many image pixels make one logical pixel of the screen the
	// image was taken from - its device pixel ratio.
	COcr(const QImage& Image, qreal Scale, QSettings* pCfg, QObject* parent = nullptr);

	// Puts the recognized lines together into paragraphs. Public for testing.
	static QString Reflow(const struct SOcrLines& Lines);

signals:
	// Text is empty when nothing was found; Error is set when it went wrong.
	void Done(const QString& Text, const QString& Error);

protected:
	void run() override;

private:
	QImage		m_Image;
	qreal		m_Scale;
	EEngine		m_Engine;
	QString		m_WinLanguage;
	QString		m_TessDataDir;
	QStringList	m_TessLanguages;
};
