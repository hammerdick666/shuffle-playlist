#include "playlist-dock.h"
#include "playlist-engine.h"

#include <QAction>
#include <QCheckBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QScrollBar>
#include <QSet>
#include <QShortcut>
#include <QSlider>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString baseName(const QString &p)
{
	return p.mid(p.lastIndexOf(QLatin1Char('/')) + 1);
}

QString playMarker()
{
	return QString(QChar(0x25B6)) + QLatin1Char(' '); // right-pointing triangle
}

} // namespace

PlaylistDock::PlaylistDock(PlaylistEngine *engine, QWidget *parent) : QWidget(parent), m_engine(engine)
{
	setAcceptDrops(true);
	auto *root = new QVBoxLayout(this);

	// ---- status ----
	m_status = new QLabel(tr("Stopped"));
	QFont bold = m_status->font();
	bold.setBold(true);
	m_status->setFont(bold);
	m_nowPlaying = new QLabel(tr("Not playing"));
	m_nowPlaying->setWordWrap(true);
	root->addWidget(m_status);
	root->addWidget(m_nowPlaying);

	// ---- transport ----
	auto *transport = new QHBoxLayout;
	m_startBtn = new QPushButton(tr("Start"));
	m_stopBtn = new QPushButton(tr("Stop"));
	auto *skipBtn = new QPushButton(tr("Skip"));
	auto *reshuffleBtn = new QPushButton(tr("Reshuffle"));
	transport->addWidget(m_startBtn);
	transport->addWidget(m_stopBtn);
	transport->addWidget(skipBtn);
	transport->addWidget(reshuffleBtn);
	root->addLayout(transport);

	// ---- up next ----
	root->addWidget(new QLabel(tr("Up next:")));
	m_upNext = new QListWidget;
	m_upNext->setSelectionMode(QAbstractItemView::NoSelection);
	m_upNext->setFocusPolicy(Qt::NoFocus);
	m_upNext->setMaximumHeight(110);
	root->addWidget(m_upNext);

	// ---- library ----
	m_libraryLabel = new QLabel(tr("Library"));
	root->addWidget(m_libraryLabel);
	m_list = new QListWidget;
	m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_list->setContextMenuPolicy(Qt::CustomContextMenu);
	m_list->setUniformItemSizes(true);
	root->addWidget(m_list, 1);

	auto *libButtons = new QHBoxLayout;
	auto *addFilesBtn = new QPushButton(tr("Add files"));
	auto *addFolderBtn = new QPushButton(tr("Add folder"));
	auto *removeBtn = new QPushButton(tr("Remove"));
	auto *nextBtn = new QPushButton(tr("Play next"));
	auto *clearBtn = new QPushButton(tr("Clear"));
	libButtons->addWidget(addFilesBtn);
	libButtons->addWidget(addFolderBtn);
	libButtons->addWidget(removeBtn);
	libButtons->addWidget(nextBtn);
	libButtons->addWidget(clearBtn);
	root->addLayout(libButtons);

	auto *hint = new QLabel(tr("Tip: drag video files or folders onto this panel. Changes apply live."));
	hint->setWordWrap(true);
	root->addWidget(hint);

	// ---- settings ----
	m_gapLabel = new QLabel;
	root->addWidget(m_gapLabel);
	m_gapSlider = new QSlider(Qt::Horizontal);
	m_gapSlider->setRange(10, 95);
	m_gapSlider->setSingleStep(5);
	m_gapSlider->setPageStep(5);
	m_gapSlider->setValue(m_engine->gapPercent());
	root->addWidget(m_gapSlider);

	m_recurse = new QCheckBox(tr("Include subfolders when adding a folder"));
	m_recurse->setChecked(true);
	root->addWidget(m_recurse);

	m_sync = new QCheckBox(tr("Start/stop with the stream"));
	m_sync->setChecked(m_engine->syncWithStream());
	root->addWidget(m_sync);

	auto *nameRow = new QHBoxLayout;
	nameRow->addWidget(new QLabel(tr("Media source name:")));
	m_sourceName = new QLineEdit(m_engine->sourceName());
	nameRow->addWidget(m_sourceName, 1);
	root->addLayout(nameRow);

	m_message = new QLabel;
	m_message->setWordWrap(true);
	root->addWidget(m_message);

	// ---- wiring: engine -> UI ----
	connect(m_engine, &PlaylistEngine::libraryChanged, this, &PlaylistDock::refreshLibrary);
	connect(m_engine, &PlaylistEngine::queueChanged, this, &PlaylistDock::refreshQueue);
	connect(m_engine, &PlaylistEngine::nowPlayingChanged, this, &PlaylistDock::refreshNowPlaying);
	connect(m_engine, &PlaylistEngine::runningChanged, this, &PlaylistDock::refreshRunning);
	connect(m_engine, &PlaylistEngine::message, this, &PlaylistDock::showMessage);

	// ---- wiring: UI -> engine ----
	connect(m_startBtn, &QPushButton::clicked, m_engine, &PlaylistEngine::start);
	connect(m_stopBtn, &QPushButton::clicked, m_engine, &PlaylistEngine::stop);
	connect(skipBtn, &QPushButton::clicked, m_engine, &PlaylistEngine::skip);
	connect(reshuffleBtn, &QPushButton::clicked, m_engine, &PlaylistEngine::reshuffle);

	connect(addFilesBtn, &QPushButton::clicked, this, &PlaylistDock::onAddFiles);
	connect(addFolderBtn, &QPushButton::clicked, this, &PlaylistDock::onAddFolder);
	connect(removeBtn, &QPushButton::clicked, this, &PlaylistDock::onRemoveSelected);
	connect(nextBtn, &QPushButton::clicked, this, &PlaylistDock::onPlayNextSelected);
	connect(clearBtn, &QPushButton::clicked, this, &PlaylistDock::onClear);
	connect(m_list, &QListWidget::customContextMenuRequested, this, &PlaylistDock::onContextMenu);

	auto *delShortcut = new QShortcut(QKeySequence(QKeySequence::Delete), m_list);
	delShortcut->setContext(Qt::WidgetShortcut);
	connect(delShortcut, &QShortcut::activated, this, &PlaylistDock::onRemoveSelected);

	connect(m_gapSlider, &QSlider::valueChanged, this, &PlaylistDock::onGapChanged);
	connect(m_sync, &QCheckBox::toggled, m_engine, &PlaylistEngine::setSyncWithStream);
	connect(m_sourceName, &QLineEdit::editingFinished, this,
		[this]() { m_engine->setSourceName(m_sourceName->text()); });

	refreshLibrary();
	refreshQueue();
	refreshNowPlaying();
	refreshRunning(m_engine->isRunning());
	updateGapLabel();
}

// ---------------------------------------------------------------- refresh

void PlaylistDock::refreshLibrary()
{
	QSet<QString> selected;
	for (QListWidgetItem *it : m_list->selectedItems())
		selected.insert(it->data(Qt::UserRole).toString());
	const int scroll = m_list->verticalScrollBar()->value();

	QStringList paths = m_engine->library();
	std::sort(paths.begin(), paths.end(), [](const QString &a, const QString &b) {
		return baseName(a).compare(baseName(b), Qt::CaseInsensitive) < 0;
	});

	m_list->setUpdatesEnabled(false);
	m_list->clear();
	for (const QString &p : paths) {
		auto *item = new QListWidgetItem(baseName(p), m_list);
		item->setData(Qt::UserRole, p);
		item->setToolTip(QDir::toNativeSeparators(p));
		if (selected.contains(p))
			item->setSelected(true);
	}
	m_list->setUpdatesEnabled(true);
	m_list->verticalScrollBar()->setValue(scroll);

	m_libraryLabel->setText(tr("Library: %1 videos").arg(paths.size()));
	highlightCurrent();
	updateGapLabel();
}

void PlaylistDock::refreshQueue()
{
	m_upNext->clear();
	for (const QString &p : m_engine->upcoming(8))
		m_upNext->addItem(baseName(p));
}

void PlaylistDock::refreshNowPlaying()
{
	const QString cur = m_engine->nowPlaying();
	m_nowPlaying->setText(cur.isEmpty() ? tr("Not playing") : tr("Now playing: %1").arg(baseName(cur)));
	highlightCurrent();
}

void PlaylistDock::refreshRunning(bool running)
{
	m_status->setText(running ? tr("PLAYLIST RUNNING") : tr("Stopped"));
	m_startBtn->setEnabled(!running);
	m_stopBtn->setEnabled(running);
}

void PlaylistDock::showMessage(const QString &text)
{
	m_message->setText(text);
	QTimer::singleShot(8000, this, [this, text]() {
		if (m_message->text() == text)
			m_message->clear();
	});
}

void PlaylistDock::highlightCurrent()
{
	const QString cur = m_engine->nowPlaying().toLower();
	for (int i = 0; i < m_list->count(); ++i) {
		QListWidgetItem *item = m_list->item(i);
		const QString path = item->data(Qt::UserRole).toString();
		const bool isCur = !cur.isEmpty() && path.toLower() == cur;
		QFont f = item->font();
		f.setBold(isCur);
		item->setFont(f);
		item->setText((isCur ? playMarker() : QString()) + baseName(path));
	}
}

void PlaylistDock::updateGapLabel()
{
	m_gapLabel->setText(tr("Minimum gap before a repeat: %1% (about %2 videos)")
				    .arg(m_gapSlider->value())
				    .arg(m_engine->effectiveGap()));
}

// ---------------------------------------------------------------- actions

QStringList PlaylistDock::selectedPaths() const
{
	QStringList out;
	for (QListWidgetItem *it : m_list->selectedItems())
		out << it->data(Qt::UserRole).toString();
	return out;
}

void PlaylistDock::onAddFiles()
{
	const QStringList files = QFileDialog::getOpenFileNames(
		this, tr("Add videos"), m_lastDir,
		tr("Video files (*.mp4 *.mkv *.mov *.avi *.webm *.flv *.ts *.m4v *.wmv *.mpg *.mpeg);;All files (*)"));
	if (files.isEmpty())
		return;
	m_lastDir = QFileInfo(files.first()).absolutePath();
	m_engine->addFiles(files);
}

void PlaylistDock::onAddFolder()
{
	const QString dir = QFileDialog::getExistingDirectory(this, tr("Add folder of videos"), m_lastDir);
	if (dir.isEmpty())
		return;
	m_lastDir = dir;
	m_engine->addFolder(dir, m_recurse->isChecked());
}

void PlaylistDock::onRemoveSelected()
{
	const QStringList sel = selectedPaths();
	if (!sel.isEmpty())
		m_engine->removeFiles(sel);
}

void PlaylistDock::onPlayNextSelected()
{
	const QStringList sel = selectedPaths();
	if (!sel.isEmpty())
		m_engine->playNext(sel);
}

void PlaylistDock::onClear()
{
	if (m_engine->library().isEmpty())
		return;
	const auto answer = QMessageBox::question(this, tr("Clear library"),
						  tr("Remove ALL videos from the library?\nThe current video will finish playing."));
	if (answer == QMessageBox::Yes)
		m_engine->clearLibrary();
}

void PlaylistDock::onGapChanged(int value)
{
	m_engine->setGapPercent(value);
	updateGapLabel();
}

void PlaylistDock::onContextMenu(const QPoint &pos)
{
	if (selectedPaths().isEmpty())
		return;
	QMenu menu(this);
	QAction *next = menu.addAction(tr("Play next"));
	QAction *remove = menu.addAction(tr("Remove from library"));
	QAction *chosen = menu.exec(m_list->viewport()->mapToGlobal(pos));
	if (chosen == next)
		onPlayNextSelected();
	else if (chosen == remove)
		onRemoveSelected();
}

// ---------------------------------------------------------------- drag & drop

void PlaylistDock::dragEnterEvent(QDragEnterEvent *event)
{
	if (event->mimeData()->hasUrls())
		event->acceptProposedAction();
}

void PlaylistDock::dropEvent(QDropEvent *event)
{
	QStringList files;
	for (const QUrl &url : event->mimeData()->urls()) {
		const QString local = url.toLocalFile();
		if (local.isEmpty())
			continue;
		if (QFileInfo(local).isDir())
			m_engine->addFolder(local, m_recurse->isChecked());
		else if (PlaylistEngine::isVideoFile(local))
			files << local;
	}
	if (!files.isEmpty())
		m_engine->addFiles(files);
	event->acceptProposedAction();
}
