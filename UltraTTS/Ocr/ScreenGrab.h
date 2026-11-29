#pragma once

#include <QImage>
#include <QList>
#include <QObject>
#include <QPixmap>
#include <QWidget>

class QScreen;

//
// Lets the user pick a rectangle of the screen: the screens freeze and dim,
// the rectangle is dragged with the mouse, Esc or the right button cancels.
//
// What is shown is a picture of each screen taken at the start, in a window
// covering that screen - so the picked area is cut from that picture, and is
// what was on the screen before anything of this appeared.
//
// This takes the picture with QScreen::grabWindow, which works on Windows and
// under X11. Under Wayland an application may not look at the screen; there
// the picture has to come from the desktop's screenshot portal instead.
//
class CScreenGrab : public QObject
{
	Q_OBJECT

public:
	CScreenGrab(QObject* parent = nullptr);
	~CScreenGrab();

	// False if no screen could be captured.
	bool Start();

signals:
	// Scale: image pixels per logical pixel of the screen it was taken from.
	void Grabbed(const QImage& Image, qreal Scale);
	void Canceled();

private slots:
	void OnSelected(const QImage& Image, qreal Scale);
	void OnCanceled();

private:
	void Close();

	QList<class CGrabOverlay*> m_Overlays;
};

// The window on one screen.
class CGrabOverlay : public QWidget
{
	Q_OBJECT

public:
	CGrabOverlay(QScreen* pScreen, const QPixmap& Shot);

signals:
	void Selected(const QImage& Image, qreal Scale);
	void Canceled();

protected:
	void paintEvent(QPaintEvent* pEvent) override;
	void mousePressEvent(QMouseEvent* pEvent) override;
	void mouseMoveEvent(QMouseEvent* pEvent) override;
	void mouseReleaseEvent(QMouseEvent* pEvent) override;
	void keyPressEvent(QKeyEvent* pEvent) override;

private:
	QRect Selection() const { return QRect(m_Start, m_End).normalized(); }

	QPixmap	m_Shot;
	QPoint	m_Start;
	QPoint	m_End;
	bool	m_bDragging;
};
