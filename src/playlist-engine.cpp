#include "playlist-engine.h"

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <graphics/vec2.h>

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

namespace {

QString normalizePath(const QString &p)
{
	return QDir::cleanPath(QFileInfo(p).absoluteFilePath());
}

QString keyOf(const QString &p)
{
	return p.toLower();
}

QString baseName(const QString &p)
{
	return p.mid(p.lastIndexOf(QLatin1Char('/')) + 1);
}

QString configFilePath()
{
	char *dir = obs_module_config_path("");
	QString base = dir ? QString::fromUtf8(dir) : QString();
	bfree(dir);
	if (base.isEmpty())
		base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	QDir().mkpath(base);
	return QDir(base).filePath(QStringLiteral("shuffle-playlist.json"));
}

} // namespace

PlaylistEngine::PlaylistEngine(QObject *parent) : QObject(parent)
{
	m_sinceSet.start();

	m_tick.setInterval(500);
	connect(&m_tick, &QTimer::timeout, this, &PlaylistEngine::tick);

	m_saveTimer.setSingleShot(true);
	m_saveTimer.setInterval(2000);
	connect(&m_saveTimer, &QTimer::timeout, this, &PlaylistEngine::save);
}

bool PlaylistEngine::isVideoFile(const QString &path)
{
	static const QStringList suffixes = {
		QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("mov"),
		QStringLiteral("avi"), QStringLiteral("webm"), QStringLiteral("flv"),
		QStringLiteral("ts"),  QStringLiteral("m4v"), QStringLiteral("wmv"),
		QStringLiteral("mpg"), QStringLiteral("mpeg")};
	return suffixes.contains(QFileInfo(path).suffix().toLower());
}

// ---------------------------------------------------------------- library

int PlaylistEngine::addFiles(const QStringList &paths)
{
	int added = 0;
	for (const QString &raw : paths) {
		if (!QFileInfo(raw).isFile())
			continue;
		const QString p = normalizePath(raw);
		const QString k = keyOf(p);
		if (m_keys.contains(k))
			continue;
		m_keys.insert(k);
		m_library.append(p);
		++added;

		// Live insert: if a cycle is in progress, drop the new video at a
		// random spot in the remaining queue. If the queue is empty, it
		// will be included automatically in the next shuffle.
		if (!m_queue.isEmpty()) {
			const int pos = int(QRandomGenerator::global()->bounded(m_queue.size() + 1));
			m_queue.insert(pos, p);
		}
	}

	if (added > 0) {
		emit libraryChanged();
		emit queueChanged();
		scheduleSave();
	}
	emit message(tr("Added %1 video(s). Library: %2.").arg(added).arg(m_library.size()));
	return added;
}

int PlaylistEngine::addFolder(const QString &folder, bool recursive)
{
	QStringList found;
	QDirIterator it(folder, QDir::Files,
			recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
	while (it.hasNext()) {
		const QString f = it.next();
		if (isVideoFile(f))
			found << f;
	}
	return addFiles(found);
}

void PlaylistEngine::removeFiles(const QStringList &paths)
{
	QSet<QString> rm;
	for (const QString &p : paths)
		rm.insert(keyOf(normalizePath(p)));
	if (rm.isEmpty())
		return;

	const auto dropFrom = [&rm](QStringList &list) {
		list.erase(std::remove_if(list.begin(), list.end(),
					  [&rm](const QString &s) { return rm.contains(keyOf(s)); }),
			   list.end());
	};

	const int before = m_library.size();
	dropFrom(m_library);
	dropFrom(m_queue);
	for (const QString &k : rm)
		m_keys.remove(k);

	const int removed = before - int(m_library.size());
	if (!m_current.isEmpty() && rm.contains(keyOf(m_current)))
		emit message(tr("Removed %1 video(s). The current video will finish, then it will not return.")
				     .arg(removed));
	else
		emit message(tr("Removed %1 video(s). Library: %2.").arg(removed).arg(m_library.size()));

	emit libraryChanged();
	emit queueChanged();
	scheduleSave();
}

void PlaylistEngine::clearLibrary()
{
	m_library.clear();
	m_keys.clear();
	m_queue.clear();
	emit libraryChanged();
	emit queueChanged();
	emit message(tr("Library cleared. The current video will finish."));
	scheduleSave();
}

// ---------------------------------------------------------------- queue

int PlaylistEngine::gapFor(int n) const
{
	if (n <= 1)
		return 0;
	const int g = n * m_gapPercent / 100;
	return qBound(1, g, n - 1);
}

/*
 * Build a shuffled queue containing every video once, such that no video
 * is placed before `gap` other videos have played since its last play.
 * Greedy random placement: at each position pick randomly among videos
 * that are allowed there. This cannot dead-end when gap <= n - 1.
 */
void PlaylistEngine::rebuildQueue()
{
	const int n = int(m_library.size());
	if (n <= 1) {
		m_queue = m_library;
		return;
	}

	const int gap = gapFor(n);

	// earliest queue position each video may take (history[-d] = played d videos ago)
	QHash<QString, int> minPos;
	const int hist = int(m_history.size());
	for (int d = 1; d <= qMin(gap, hist); ++d) {
		const QString k = keyOf(m_history.at(hist - d));
		minPos[k] = qMax(minPos.value(k, 0), gap - d + 1);
	}

	QStringList remaining = m_library;
	QStringList result;
	result.reserve(n);

	for (int p = 0; p < n; ++p) {
		QVector<int> eligible;
		for (int i = 0; i < remaining.size(); ++i) {
			if (minPos.value(keyOf(remaining.at(i)), 0) <= p)
				eligible.append(i);
		}
		int pick;
		if (eligible.isEmpty())
			pick = int(QRandomGenerator::global()->bounded(remaining.size()));
		else
			pick = eligible.at(int(QRandomGenerator::global()->bounded(eligible.size())));
		result.append(remaining.takeAt(pick));
	}
	m_queue = result;
}

QStringList PlaylistEngine::upcoming(int count) const
{
	return m_queue.mid(0, count);
}

void PlaylistEngine::reshuffle()
{
	rebuildQueue();
	emit queueChanged();
	emit message(tr("Reshuffled. Minimum gap: %1 videos.").arg(effectiveGap()));
}

void PlaylistEngine::playNext(const QStringList &paths)
{
	// Insert in reverse so the first selected ends up first.
	for (int i = int(paths.size()) - 1; i >= 0; --i) {
		const QString p = normalizePath(paths.at(i));
		if (!m_keys.contains(keyOf(p)))
			continue;
		m_queue.removeAll(p);
		m_queue.prepend(p);
	}
	emit queueChanged();
	emit message(tr("Queued to play next."));
}

// ---------------------------------------------------------------- OBS source

obs_source *PlaylistEngine::getOrCreateSource()
{
	const QByteArray name = m_sourceName.toUtf8();
	obs_source_t *src = obs_get_source_by_name(name.constData());
	if (src)
		return src;

	obs_data_t *s = obs_data_create();
	obs_data_set_bool(s, "is_local_file", true);
	obs_data_set_bool(s, "looping", false);
	obs_data_set_bool(s, "close_when_inactive", false);
	obs_data_set_bool(s, "restart_on_activate", false);
	src = obs_source_create("ffmpeg_source", name.constData(), s, nullptr);
	obs_data_release(s);
	if (!src)
		return nullptr;

	obs_source_t *sceneSource = obs_frontend_get_current_scene();
	if (sceneSource) {
		obs_scene_t *scene = obs_scene_from_source(sceneSource);
		obs_sceneitem_t *item = scene ? obs_scene_add(scene, src) : nullptr;
		struct obs_video_info ovi;
		if (item && obs_get_video_info(&ovi)) {
			struct vec2 bounds;
			vec2_set(&bounds, float(ovi.base_width), float(ovi.base_height));
			obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_SCALE_INNER);
			obs_sceneitem_set_bounds(item, &bounds);
		}
		obs_source_release(sceneSource);
	}
	blog(LOG_INFO, "[shuffle-playlist] Created media source '%s'", name.constData());
	return src; // caller releases
}

bool PlaylistEngine::loadIntoSource(const QString &path)
{
	obs_source_t *src = getOrCreateSource();
	if (!src)
		return false;

	const QByteArray file = QDir::toNativeSeparators(path).toUtf8();
	obs_data_t *s = obs_data_create();
	obs_data_set_bool(s, "is_local_file", true);
	obs_data_set_string(s, "local_file", file.constData());
	obs_data_set_bool(s, "looping", false);
	obs_data_set_bool(s, "close_when_inactive", false);
	obs_source_update(src, s);
	obs_data_release(s);
	obs_source_release(src);
	return true;
}

void PlaylistEngine::advance()
{
	const int maxAttempts = int(m_library.size()) + 1;
	for (int i = 0; i < maxAttempts; ++i) {
		if (m_queue.isEmpty())
			rebuildQueue();
		if (m_queue.isEmpty())
			break;

		const QString path = m_queue.takeFirst();
		if (!QFileInfo::exists(path)) {
			emit message(tr("Skipped missing file: %1").arg(baseName(path)));
			continue;
		}
		if (!loadIntoSource(path))
			continue;

		m_current = path;
		m_history.append(path);
		if (m_history.size() > 5000)
			m_history = m_history.mid(m_history.size() - 5000);
		m_sinceSet.restart();

		blog(LOG_INFO, "[shuffle-playlist] Now playing: %s", path.toUtf8().constData());
		emit nowPlayingChanged();
		emit queueChanged();
		scheduleSave();
		return;
	}

	// nothing playable right now; tick() will retry
	m_sinceSet.restart();
	emit queueChanged();
}

void PlaylistEngine::tick()
{
	if (!m_running || m_sinceSet.elapsed() < 1000)
		return;

	const QByteArray name = m_sourceName.toUtf8();
	obs_source_t *src = obs_get_source_by_name(name.constData());
	if (!src) {
		// The source was deleted by the user: recreate it and resume.
		if (m_sinceSet.elapsed() > 3000) {
			if (m_current.isEmpty() || !loadIntoSource(m_current))
				advance();
			m_sinceSet.restart();
		}
		return;
	}

	const obs_media_state state = obs_source_media_get_state(src);
	const bool active = obs_source_active(src);
	obs_source_release(src);

	if (state == OBS_MEDIA_STATE_ENDED || state == OBS_MEDIA_STATE_ERROR) {
		advance();
	} else if ((state == OBS_MEDIA_STATE_NONE || state == OBS_MEDIA_STATE_STOPPED) && active &&
		   m_sinceSet.elapsed() > 5000) {
		blog(LOG_WARNING, "[shuffle-playlist] Video failed to start, skipping.");
		advance();
	}
}

// ---------------------------------------------------------------- control

void PlaylistEngine::start()
{
	if (m_running)
		return;
	if (m_library.isEmpty()) {
		emit message(tr("Add some videos first."));
		return;
	}
	m_running = true;
	if (m_queue.isEmpty())
		rebuildQueue();
	m_tick.start();
	emit runningChanged(true);
	emit message(tr("Started. %1 videos, minimum gap %2.").arg(m_library.size()).arg(effectiveGap()));
	advance();
}

void PlaylistEngine::stop()
{
	if (!m_running)
		return;
	m_running = false;
	m_tick.stop();

	const QByteArray name = m_sourceName.toUtf8();
	obs_source_t *src = obs_get_source_by_name(name.constData());
	if (src) {
		obs_source_media_stop(src);
		obs_source_release(src);
	}
	m_current.clear();
	emit nowPlayingChanged();
	emit runningChanged(false);
	emit message(tr("Stopped."));
	scheduleSave();
}

void PlaylistEngine::skip()
{
	if (m_running)
		advance();
}

void PlaylistEngine::handleStreamEvent(bool started)
{
	if (!m_syncWithStream)
		return;
	if (started)
		start();
	else
		stop();
}

// ---------------------------------------------------------------- settings

void PlaylistEngine::setGapPercent(int percent)
{
	m_gapPercent = qBound(10, percent, 95);
	scheduleSave();
}

void PlaylistEngine::setSourceName(const QString &name)
{
	if (name.trimmed().isEmpty())
		return;
	m_sourceName = name.trimmed();
	scheduleSave();
}

void PlaylistEngine::setSyncWithStream(bool on)
{
	m_syncWithStream = on;
	scheduleSave();
}

// ---------------------------------------------------------------- persistence

void PlaylistEngine::scheduleSave()
{
	m_saveTimer.start();
}

void PlaylistEngine::save()
{
	QJsonObject o;
	QJsonArray lib;
	for (const QString &p : m_library)
		lib.append(p);
	o.insert(QStringLiteral("library"), lib);

	QJsonArray hist;
	const int start = qMax(0, int(m_history.size()) - 2000);
	for (int i = start; i < m_history.size(); ++i)
		hist.append(m_history.at(i));
	o.insert(QStringLiteral("history"), hist);

	o.insert(QStringLiteral("gapPercent"), m_gapPercent);
	o.insert(QStringLiteral("sourceName"), m_sourceName);
	o.insert(QStringLiteral("syncWithStream"), m_syncWithStream);

	QSaveFile f(configFilePath());
	if (f.open(QIODevice::WriteOnly)) {
		f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
		f.commit();
	}
}

void PlaylistEngine::load()
{
	QFile f(configFilePath());
	if (!f.open(QIODevice::ReadOnly))
		return;
	const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
	if (!doc.isObject())
		return;
	const QJsonObject o = doc.object();

	m_library.clear();
	m_keys.clear();
	for (const QJsonValue &v : o.value(QStringLiteral("library")).toArray()) {
		const QString p = v.toString();
		if (p.isEmpty() || m_keys.contains(keyOf(p)))
			continue;
		m_keys.insert(keyOf(p));
		m_library.append(p);
	}

	m_history.clear();
	for (const QJsonValue &v : o.value(QStringLiteral("history")).toArray())
		m_history.append(v.toString());

	m_gapPercent = qBound(10, o.value(QStringLiteral("gapPercent")).toInt(60), 95);
	const QString sn = o.value(QStringLiteral("sourceName")).toString();
	if (!sn.isEmpty())
		m_sourceName = sn;
	m_syncWithStream = o.value(QStringLiteral("syncWithStream")).toBool(true);

	emit libraryChanged();
}
