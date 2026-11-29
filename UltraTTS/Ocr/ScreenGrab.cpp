#include "stdafx.h"
#include "ScreenGrab.h"

CScreenGrab::CScreenGrab(QObject* parent)
	: QObject(parent)
{
}

CScreenGrab::~CScreenGrab()
{
	Close();
}

bool CScreenGrab::Start()
{
	Close();

	// All pictures first, all windows after: no window of ours in a picture.
	QList<QPair<QScreen*, QPixmap> > Shots;
	foreach(QScreen* pScreen, QGuiApplication::screens())
	{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
		QPixmap Shot = pScreen->grabWindow(0);
#else
		// Qt 5 counts from the origin of the desktop, not of the screen.
		QRect Geometry = pScreen->geometry();
		QPixmap Shot = pScreen->grabWindow(0, Geometry.x(), Geometry.y(), Geometry.width(), Geometry.height());
#endif
		if (!Shot.isNull())
			Shots.append(qMakePair(pScreen, Shot));
	}
	if (Shots.isEmpty())
		return false;

	for (int i = 0; i < Shots.size(); i++)
	{
		CGrabOverlay* pOverlay = new CGrabOverlay(Shots[i].first, Shots[i].second);
		connect(pOverlay, SIGNAL(Selected(const QImage&, qreal)), this, SLOT(OnSelected(const QImage&, qreal)));
		connect(pOverlay, SIGNAL(Canceled()), this, SLOT(OnCanceled()));
		m_Overlays.append(pOverlay);
	}

	// The one under the mouse gets the keyboard, for Esc.
	CGrabOverlay* pActive = m_Overlays.first();
	foreach(CGrabOverlay* pOverlay, m_Overlays)
	{
		pOverlay->show();
		if (pOverlay->geometry().contains(QCursor::pos()))
			pActive = pOverlay;
	}
	pActive->raise();
	pActive->activateWindow();
	pActive->setFocus();
	return true;
}

void CScreenGrab::Close()
{
	foreach(CGrabOverlay* pOverlay, m_Overlays)
	{
		pOverlay->hide();
		pOverlay->deleteLater();
	}
	m_Overlays.clear();
}

void CScreenGrab::OnSelected(const QImage& Image, qreal Scale)
{
	Close();
	emit Grabbed(Image, Scale);
}

void CScreenGrab::OnCanceled()
{
	Close();
	emit Canceled();
}


CGrabOverlay::CGrabOverlay(QScreen* pScreen, const QPixmap& Shot)
	: QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool | Qt::X11BypassWindowManagerHint)
{
	m_Shot = Shot;
	m_bDragging = false;

	setAttribute(Qt::WA_DeleteOnClose, false);
	setAttribute(Qt::WA_OpaquePaintEvent);
	setCursor(Qt::CrossCursor);
	setFocusPolicy(Qt::StrongFocus);
	setMouseTracking(true);

	// Made on its screen before it is sized, so that it gets that screen's
	// scaling and not the primary one's.
	setGeometry(pScreen->geometry());
	create();
	if (windowHandle())
		windowHandle()->setScreen(pScreen);
	setGeometry(pScreen->geometry());
}

void CGrabOverlay::paintEvent(QPaintEvent*)
{
	QPainter Painter(this);

	// The picture as it was taken, pixel for pixel.
	Painter.drawPixmap(rect(), m_Shot, m_Shot.rect());

	QRect Sel = m_bDragging ? Selection() : QRect();

	// Everything but the selection is dimmed.
	QRegion Dim(rect());
	if (!Sel.isEmpty())
		Dim -= Sel;
	Painter.setClipRegion(Dim);
	Painter.fillRect(rect(), QColor(0, 0, 0, 110));
	Painter.setClipping(false);

	if (!Sel.isEmpty())
	{
		Painter.setPen(QPen(QColor(0, 150, 255), 1));
		Painter.drawRect(Sel.adjusted(0, 0, -1, -1));
	}
	else
	{
		QString Hint = tr("Drag a rectangle around the text to read - Esc to cancel");
		QFont Font = font();
		Font.setPointSize(Font.pointSize() + 3);
		Painter.setFont(Font);
		QRect Box = Painter.fontMetrics().boundingRect(Hint).adjusted(-14, -8, 14, 8);
		Box.moveCenter(QPoint(width() / 2, 60));
		Painter.setPen(Qt::NoPen);
		Painter.setBrush(QColor(0, 0, 0, 170));
		Painter.drawRoundedRect(Box, 6, 6);
		Painter.setPen(Qt::white);
		Painter.drawText(Box, Qt::AlignCenter, Hint);
	}
}

void CGrabOverlay::mousePressEvent(QMouseEvent* pEvent)
{
	if (pEvent->button() == Qt::LeftButton)
	{
		m_Start = m_End = pEvent->pos();
		m_bDragging = true;
		update();
	}
	else
		emit Canceled();
}

void CGrabOverlay::mouseMoveEvent(QMouseEvent* pEvent)
{
	if (m_bDragging)
	{
		m_End = pEvent->pos();
		update();
	}
}

void CGrabOverlay::mouseReleaseEvent(QMouseEvent* pEvent)
{
	if (pEvent->button() != Qt::LeftButton || !m_bDragging)
		return;

	m_End = pEvent->pos();
	m_bDragging = false;

	QRect Sel = Selection().intersected(rect());
	// A click, or a slip of the hand: nothing meant to be read.
	if (Sel.width() < 8 || Sel.height() < 8)
	{
		emit Canceled();
		return;
	}

	// From the window's coordinates to the picture's pixels. The picture may
	// have more pixels than the window has points - a scaled screen.
	qreal ScaleX = width() > 0 ? (qreal)m_Shot.width() / width() : 1.0;
	qreal ScaleY = height() > 0 ? (qreal)m_Shot.height() / height() : 1.0;
	QRect Pixels(qRound(Sel.x() * ScaleX), qRound(Sel.y() * ScaleY), qRound(Sel.width() * ScaleX), qRound(Sel.height() * ScaleY));
	Pixels = Pixels.intersected(m_Shot.rect());

	QImage Image = m_Shot.copy(Pixels).toImage();
	Image.setDevicePixelRatio(1.0);
	emit Selected(Image, ScaleX);
}

void CGrabOverlay::keyPressEvent(QKeyEvent* pEvent)
{
	if (pEvent->key() == Qt::Key_Escape)
		emit Canceled();
	else
		QWidget::keyPressEvent(pEvent);
}
