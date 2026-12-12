#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>

#include <QWidget>

#include "playlist-dock.h"
#include "playlist-engine.h"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

MODULE_EXPORT const char *obs_module_description(void)
{
	return "Shuffles a library of videos and plays them non-stop (24/7), with live add/remove.";
}

static const char *kDockId = "shuffle247_playlist_dock";
static PlaylistEngine *g_engine = nullptr;
static bool g_dockAdded = false;

static void create_dock()
{
	if (g_engine)
		return;

	g_engine = new PlaylistEngine();
	g_engine->load();

	PlaylistDock *dock = new PlaylistDock(g_engine);
	QWidget *widget = static_cast<QWidget *>(dock);
	if (!obs_frontend_add_dock_by_id(kDockId, "Shuffle 24/7 Playlist", static_cast<void *>(widget))) {
		obs_log(LOG_ERROR, "Could not add the dock (OBS 30 or newer is required).");
		delete dock;
		delete g_engine;
		g_engine = nullptr;
		return;
	}
	g_dockAdded = true;
}

static void destroy_dock()
{
	if (g_dockAdded) {
		obs_frontend_remove_dock(kDockId); // also deletes the widget
		g_dockAdded = false;
	}
	if (g_engine) {
		g_engine->save();
		delete g_engine;
		g_engine = nullptr;
	}
}

static void on_frontend_event(enum obs_frontend_event event, void *)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		create_dock();
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STARTED:
		if (g_engine)
			g_engine->handleStreamEvent(true);
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		if (g_engine)
			g_engine->handleStreamEvent(false);
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		destroy_dock();
		break;
	default:
		break;
	}
}

bool obs_module_load(void)
{
	obs_frontend_add_event_callback(on_frontend_event, nullptr);
	obs_log(LOG_INFO, "Shuffle 24/7 Playlist loaded (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(on_frontend_event, nullptr);
	destroy_dock();
}
