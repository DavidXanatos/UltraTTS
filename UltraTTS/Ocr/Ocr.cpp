#include "stdafx.h"
#include "Ocr.h"
#include "OcrEngines.h"

#include <climits>
#include <cmath>

struct SOcrLines
{
	std::vector<SOcrLine> Lines;
};

bool COcr::HasWindows()
{
#ifdef _WIN32
	// Asked once: it does not change while the program runs, and asking means
	// starting up WinRT.
	static int Available = -1;
	if (Available == -1)
		Available = WinOcr_Available() ? 1 : 0;
	return Available == 1;
#else
	return false;
#endif
}

bool COcr::HasTesseract()
{
#ifdef USE_TESSERACT
	return true;
#else
	return false;
#endif
}

COcr::EEngine COcr::Engine(QSettings* pCfg)
{
	bool bWindows = HasWindows();
	bool bTesseract = HasTesseract();

	// Windows' own by default: nothing to download, and it reads the screen
	// well. A Windows without it - Windows 7, 8 - gets Tesseract.
	QString Name = pCfg->value("Ocr/Engine", "windows").toString().toLower();
	if (Name == "tesseract" && bTesseract)
		return eTesseract;
	if (bWindows)
		return eWindows;
	if (bTesseract)
		return eTesseract;
	return eNone;
}

QList<QPair<QString, QString> > COcr::WinLanguages()
{
	QList<QPair<QString, QString> > List;
#ifdef _WIN32
	std::vector<std::pair<std::string, std::string> > Languages = WinOcr_Languages();
	for (size_t i = 0; i < Languages.size(); i++)
		List.append(qMakePair(QString::fromStdString(Languages[i].first), QString::fromUtf8(Languages[i].second.c_str())));
#endif
	return List;
}

QString COcr::TessDataDir(QSettings* pCfg)
{
	QString AppDir = QCoreApplication::applicationDirPath();
	QString Dir = pCfg->value("Ocr/TessDataDir").toString();
	if (Dir.isEmpty())
		return AppDir + "/tessdata";
	// As with the voices: relative means relative to the program.
	return QDir::cleanPath(QDir(AppDir).absoluteFilePath(Dir));
}

QStringList COcr::TessInstalled(QSettings* pCfg)
{
	QStringList Languages;
	foreach(const QString& File, QDir(TessDataDir(pCfg)).entryList(QStringList("*.traineddata"), QDir::Files, QDir::Name))
	{
		QString Language = File.left(File.length() - 12);
		// Orientation and script detection, and equations: not languages.
		if (Language != "osd" && Language != "equ")
			Languages.append(Language);
	}
	return Languages;
}

QStringList COcr::TessLanguages(QSettings* pCfg)
{
	QStringList Installed = TessInstalled(pCfg);
	QStringList Languages;
	foreach(const QString& Language, pCfg->value("Ocr/TessLanguages").toString().split('+', Qt::SkipEmptyParts))
	{
		if (Installed.contains(Language))
			Languages.append(Language);
	}
	// Nothing chosen, or nothing of what was chosen is still there.
	if (Languages.isEmpty())
		Languages = Installed;
	return Languages;
}

QString COcr::Version()
{
#ifdef USE_TESSERACT
	return QString::fromLatin1(TessOcr_Version());
#else
	return QString();
#endif
}

COcr::COcr(const QImage& Image, qreal Scale, QSettings* pCfg, QObject* parent)
	: QThread(parent)
{
	// The settings are read here, on the caller's thread.
	m_Image = Image;
	m_Scale = Scale > 0 ? Scale : 1.0;
	m_Engine = Engine(pCfg);
	m_WinLanguage = pCfg->value("Ocr/WinLanguage").toString();
	m_TessDataDir = TessDataDir(pCfg);
	m_TessLanguages = TessLanguages(pCfg);
}

void COcr::run()
{
	QString Error;
	SOcrLines Result;
	std::string EngineError;
	bool bOk = false;

	//
	// Text on a screen is small for an OCR engine: at 100% scaling the capital
	// letters of ordinary text are nine or ten pixels high. Both engines do
	// better when it is enlarged first - Tesseract, made for scanned paper at
	// 300 dpi, a lot better.
	//
	double Enlarge = 1.0;
	int Dpi = qRound(96 * m_Scale);
	if (m_Engine == eTesseract)
		Enlarge = qBound(1.0, 3.0 / m_Scale, 3.0);
	else if (m_Engine == eWindows)
		Enlarge = qBound(1.0, 2.0 / m_Scale, 2.0);

	int MaxSide = 8000;
#ifdef _WIN32
	if (m_Engine == eWindows)
	{
		int WinMax = WinOcr_MaxDimension();
		if (WinMax > 0)
			MaxSide = WinMax;
	}
#endif
	int Longest = qMax(m_Image.width(), m_Image.height());
	if (Longest * Enlarge > MaxSide)
		Enlarge = (double)MaxSide / Longest;
	// Not more than some 40 megapixels either, whatever the shape.
	double Pixels = (double)m_Image.width() * m_Image.height();
	if (Pixels * Enlarge * Enlarge > 40e6)
		Enlarge = sqrt(40e6 / Pixels);

	QImage Image = m_Image.convertToFormat(QImage::Format_RGB32);
	if (qAbs(Enlarge - 1.0) > 0.01)
	{
		Image = Image.scaled(qMax(1, qRound(Image.width() * Enlarge)), qMax(1, qRound(Image.height() * Enlarge)),
			Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
		Dpi = qRound(Dpi * Enlarge);
	}

	if (Image.isNull() || Image.width() < 4 || Image.height() < 4)
	{
		emit Done(QString(), QString());
		return;
	}

	switch (m_Engine)
	{
#ifdef _WIN32
	case eWindows:
		bOk = WinOcr_Recognize(Image.constBits(), Image.width(), Image.height(), Image.bytesPerLine(),
			m_WinLanguage.toStdString(), Result.Lines, EngineError);
		break;
#endif
#ifdef USE_TESSERACT
	case eTesseract:
		if (m_TessLanguages.isEmpty())
			EngineError = tr("No Tesseract language data found in %1").arg(QDir::toNativeSeparators(m_TessDataDir)).toStdString();
		else
			bOk = TessOcr_Recognize(Image.constBits(), Image.width(), Image.height(), Image.bytesPerLine(), Dpi,
				QDir::toNativeSeparators(m_TessDataDir).toStdString(), m_TessLanguages.join("+").toStdString(), Result.Lines, EngineError);
		break;
#endif
	default:
		EngineError = tr("No text recognition is available").toStdString();
		break;
	}

	if (!bOk)
	{
		emit Done(QString(), QString::fromStdString(EngineError));
		return;
	}

	emit Done(Reflow(Result), QString());
}

namespace {

bool IsWide(QChar c)
{
	// Scripts written without spaces between words: CJK, kana, and so on.
	ushort u = c.unicode();
	return (u >= 0x2E80 && u <= 0x9FFF) || (u >= 0xF900 && u <= 0xFAFF) || (u >= 0xFF00 && u <= 0xFFEF);
}

}

//
// The engines return what they see: one line of text per line on the screen.
// Read aloud that is wrong where a paragraph was merely wrapped - the voice
// would pause at the end of each line - and right where the lines are items of
// their own: a menu, a list, a table.
//
// So a line is joined to the one before it when that one ran up to the right
// edge of the text, which is what a wrapped line does and a list item does
// not, and when there is no gap between the two as there is between
// paragraphs.
//
QString COcr::Reflow(const SOcrLines& Result)
{
	const std::vector<SOcrLine>& Lines = Result.Lines;
	if (Lines.empty())
		return QString();

	QVector<int> Heights;
	int MaxRight = 0, MinLeft = INT_MAX;
	bool bBoxes = false;
	for (size_t i = 0; i < Lines.size(); i++)
	{
		if (Lines[i].Right > Lines[i].Left && Lines[i].Bottom > Lines[i].Top)
		{
			bBoxes = true;
			Heights.append(Lines[i].Bottom - Lines[i].Top);
			MaxRight = qMax(MaxRight, Lines[i].Right);
			MinLeft = qMin(MinLeft, Lines[i].Left);
		}
	}
	std::sort(Heights.begin(), Heights.end());
	int Height = Heights.isEmpty() ? 0 : Heights[Heights.size() / 2];
	int Width = bBoxes ? MaxRight - MinLeft : 0;

	QString Text;
	for (size_t i = 0; i < Lines.size(); i++)
	{
		QString Line = QString::fromUtf8(Lines[i].Text.c_str()).trimmed();
		if (Line.isEmpty())
			continue;
		if (Text.isEmpty())
		{
			Text = Line;
			continue;
		}

		bool bJoin = false;
		if (bBoxes && i > 0 && Height > 0)
		{
			const SOcrLine& Prev = Lines[i - 1];
			const SOcrLine& Cur = Lines[i];
			int Gap = Cur.Top - Prev.Bottom;
			bool bBelow = Cur.Top > Prev.Top && Gap < Height * 7 / 10;			// directly below, no paragraph gap
			bool bFull = Prev.Right >= MaxRight - qMax(Height * 2, Width / 8);	// the line before was a full one
			bool bSameSize = qAbs((Cur.Bottom - Cur.Top) - (Prev.Bottom - Prev.Top)) <= Height / 2;	// not a heading
			bJoin = bBelow && bFull && bSameSize;
		}

		if (!bJoin)
		{
			Text += "\n" + Line;
			continue;
		}

		QChar Last = Text.at(Text.length() - 1);
		QChar First = Line.at(0);
		if (Last == '-' && Text.length() > 1 && Text.at(Text.length() - 2).isLetter() && First.isLower())
		{
			// A word divided at the end of the line.
			Text.chop(1);
			Text += Line;
		}
		else if (IsWide(Last) && IsWide(First))
			Text += Line;
		else
			Text += " " + Line;
	}
	return Text;
}
