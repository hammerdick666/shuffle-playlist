#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>

/*
 * PlaylistEngine
 * --------------
 * Owns the video library, the shuffled queue, the play history and the
 * OBS media source. Everything runs on the Qt/UI thread (timer + frontend
 * events), so no locking is needed.
 *
 * The library can be changed at any time, including while the playlist
 * is running and the stream is live. The video that is currently playing
 * is never interrupted by a library change.
 */
class PlaylistEngine : public QObject {
	Q_OBJECT

public:
	explicit PlaylistEngine(QObject *parent = nullptr);
	~PlaylistEngine() override = default;

	static bool isVideoFile(const QString &path);

	// ---- library (safe to modify while live) ----
	int addFiles(const QStringList &paths);
	int addFolder(const QString &folder, bool recursive);
	void removeFiles(const QStringList &paths);
	void clearLibrary();
	const QStringList &library() const { return m_library; }

	// ---- playback ----
	bool isRunning() const { return m_running; }
	void start();
	void stop();
	void skip();
	void reshuffle();
	void playNext(const QStringList &paths); // move to front of the queue
	QString nowPlaying() const { return m_current; }
	QStringList upcoming(int count) const;

	// ---- settings ----
	int gapPercent() const { return m_gapPercent; }
	void setGapPercent(int percent);
	int effectiveGap() const { return gapFor(m_library.size()); }
	QString sourceName() const { return m_sourceName; }
	void setSourceName(const QString &name);
	bool syncWithStream() const { return m_syncWithStream; }
	void setSyncWithStream(bool on);

	void handleStreamEvent(bool started);

	void load();
	void save();

signals:
	void libraryChanged();
	void queueChanged();
	void nowPlayingChanged();
	void runningChanged(bool running);
	void message(const QString &text);

private slots:
	void tick();

private:
	int gapFor(int libraryCount) const;
	void rebuildQueue();
	void advance();
	bool loadIntoSource(const QString &path);
	struct obs_source *getOrCreateSource();
	void scheduleSave();

	QStringList m_library;
	QSet<QString> m_keys; // lower-case paths, for fast duplicate checks
	QStringList m_queue;
	QStringList m_history; // played order, oldest first
	QString m_current;

	bool m_running = false;
	int m_gapPercent = 60;
	QString m_sourceName = QStringLiteral("Shuffle Playlist");
	bool m_syncWithStream = true;

	QTimer m_tick;
	QTimer m_saveTimer;
	QElapsedTimer m_sinceSet;
};
