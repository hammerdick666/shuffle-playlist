#pragma once

#include <QWidget>

class PlaylistEngine;
class QCheckBox;
class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSlider;

class PlaylistDock : public QWidget {
	Q_OBJECT

public:
	explicit PlaylistDock(PlaylistEngine *engine, QWidget *parent = nullptr);

protected:
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dropEvent(QDropEvent *event) override;

private slots:
	void refreshLibrary();
	void refreshQueue();
	void refreshNowPlaying();
	void refreshRunning(bool running);
	void showMessage(const QString &text);

	void onAddFiles();
	void onAddFolder();
	void onRemoveSelected();
	void onPlayNextSelected();
	void onClear();
	void onGapChanged(int value);
	void onContextMenu(const QPoint &pos);

private:
	QStringList selectedPaths() const;
	void updateGapLabel();
	void highlightCurrent();

	PlaylistEngine *m_engine;

	QLabel *m_status;
	QLabel *m_nowPlaying;
	QPushButton *m_startBtn;
	QPushButton *m_stopBtn;
	QListWidget *m_upNext;
	QLabel *m_libraryLabel;
	QListWidget *m_list;
	QSlider *m_gapSlider;
	QLabel *m_gapLabel;
	QCheckBox *m_recurse;
	QCheckBox *m_sync;
	QLineEdit *m_sourceName;
	QLabel *m_message;

	QString m_lastDir;
};
