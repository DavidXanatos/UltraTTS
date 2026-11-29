#include "stdafx.h"
#include "ScreenGrab.h"

#ifdef UTTS_PORTAL
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>

namespace {

const char* PortalService = "org.freedesktop.portal.Desktop";
const char* PortalPath = "/org/freedesktop/portal/desktop";
const char* PortalRequest = "org.freedesktop.portal.Request";

// A Wayland session, whatever this program itself runs on: it comes with the
// xcb platform plugin only, so there it is an X11 client of XWayland - and
// what XWayland shows as the screen is black where Wayland windows are.
bool IsWayland()
{
	return QGuiApplication::platformName().startsWith("wayland")
		|| qEnvironmentVariable("XDG_SESSION_TYPE").compare("wayland", Qt::CaseInsensitive) == 0
		|| !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY");
}

}
#endif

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

#ifdef UTTS_PORTAL
	if (IsWayland())
		return StartPortal();
#endif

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

//
// The portal answers in two steps: the call returns the path of a request
// object at once, and that object signals Response when the user is done -
// with the picture as a file, or without one if they canceled.
//
// The path can be told beforehand from our connection's name and a token we
// choose, and has to be: subscribing only after the call returned could miss
// the signal.
//
bool CScreenGrab::StartPortal()
{
#ifdef UTTS_PORTAL
	QDBusConnection Bus = QDBusConnection::sessionBus();
	if (!Bus.isConnected())
		return false;

	static int Counter = 0;
	QString Token = QString("ultratts_%1_%2").arg(QCoreApplication::applicationPid()).arg(++Counter);
	QString Sender = Bus.baseService().mid(1).replace('.', '_');
	m_PortalRequest = QString("%1/request/%2/%3").arg(PortalPath).arg(Sender).arg(Token);

	if (!Bus.connect(PortalService, m_PortalRequest, PortalRequest, "Response",
		this, SLOT(OnPortalResponse(uint, const QVariantMap&))))
	{
		m_PortalRequest.clear();
		return false;
	}

	QVariantMap Options;
	Options["handle_token"] = Token;
	Options["interactive"] = true; // the desktop lets the user pick the area
	Options["modal"] = false;

	QDBusMessage Call = QDBusMessage::createMethodCall(PortalService, PortalPath, "org.freedesktop.portal.Screenshot", "Screenshot");
	Call << QString() << Options;
	QDBusMessage Reply = Bus.call(Call, QDBus::Block, 5000);
	if (Reply.type() != QDBusMessage::ReplyMessage)
	{
		Close();
		return false;
	}

	// An old portal makes up the path itself; listen where it says.
	QString Path = Reply.arguments().value(0).value<QDBusObjectPath>().path();
	if (!Path.isEmpty() && Path != m_PortalRequest)
	{
		Bus.disconnect(PortalService, m_PortalRequest, PortalRequest, "Response",
			this, SLOT(OnPortalResponse(uint, const QVariantMap&)));
		m_PortalRequest = Path;
		Bus.connect(PortalService, m_PortalRequest, PortalRequest, "Response",
			this, SLOT(OnPortalResponse(uint, const QVariantMap&)));
	}
	return true;
#else
	return false;
#endif
}

void CScreenGrab::OnPortalResponse(uint Response, const QVariantMap& Results)
{
	if (m_PortalRequest.isEmpty())
		return;
	Close();

	// 0 is success, 1 the user canceling, 2 anything else.
	QString File = Response == 0 ? QUrl(Results.value("uri").toString()).toLocalFile() : QString();
	QImage Image;
	if (!File.isEmpty())
	{
		Image.load(File);
		// The desktop made this file for us, usually among the user's
		// pictures; once read it is of no use to anybody.
		QFile::remove(File);
	}
	if (Image.isNull())
	{
		emit Canceled();
		return;
	}

	// The picture is in the screen's own pixels; how many of them make a
	// logical one the portal does not say.
	QScreen* pScreen = QGuiApplication::primaryScreen();
	Image.setDevicePixelRatio(1.0);
	emit Grabbed(Image, pScreen ? pScreen->devicePixelRatio() : 1.0);
}

void CScreenGrab::Close()
{
#ifdef UTTS_PORTAL
	if (!m_PortalRequest.isEmpty())
	{
		QDBusConnection::sessionBus().disconnect(PortalService, m_PortalRequest, PortalRequest, "Response",
			this, SLOT(OnPortalResponse(uint, const QVariantMap&)));
		m_PortalRequest.clear();
	}
#endif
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
