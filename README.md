<h1 align="center">Shuffle 24/7 Playlist</h1>

<p align="center">
  <b>A dock for OBS Studio that shuffles your videos and plays them non-stop, so your 24/7 stream never runs dry.</b>
</p>

<p align="center">
  <a href="https://github.com/hammerdick666/shuffle-playlist/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/hammerdick666/shuffle-playlist?label=release"></a>
  <img alt="Platform: Windows" src="https://img.shields.io/badge/platform-Windows-0078D6">
  <img alt="OBS Studio 30+" src="https://img.shields.io/badge/OBS%20Studio-30%2B-302E31">
  <a href="LICENSE"><img alt="License: GPL-2.0" src="https://img.shields.io/badge/license-GPL--2.0-blue"></a>
</p>

---

## What it does

Pick a library of video files, press start, and the plugin plays them in random order, one after another,
until you stop it. It was built for unattended 24/7 live streams, so it keeps going when a file is
missing or broken, and you never have to stop the stream to change what is in the rotation.

## Features

- **Non-stop shuffled playback.** When one video ends, the next starts automatically, forever.
- **Add and remove videos while live.** Change the library at any time without interrupting the stream.
  The video that is playing is never cut off.
- **Smart no-repeat shuffle.** A video will not come back until a configurable share of your library
  has played (default 60%), including across reshuffles, so viewers do not see the same clips over and over.
- **A real OBS dock.** See what is playing now, what is up next, and your whole library at a glance.
- **Drag and drop.** Drop video files or whole folders onto the dock.
- **Play next.** Right-click any video to move it to the front of the queue.
- **Starts and stops with your stream** (optional), plus Start, Stop, Skip and Reshuffle buttons.
- **Remembers everything.** Your library, settings and play history are saved, so the no-repeat gap
  survives an OBS restart.
- **Self-healing.** Missing or unplayable files are skipped, and the media source is recreated if you
  delete it by accident.

<!--
Add a screenshot: upload an image to the docs/ folder of this repo (for example docs/screenshot.png),
then replace this comment with:  ![Shuffle 24/7 Playlist dock](docs/screenshot.png)
-->

## Install

**Requirements:** Windows 10/11 (64-bit) and [OBS Studio](https://obsproject.com/) 30 or newer.

1. Close OBS Studio.
2. Download the installer (`.exe`) from the [latest release](https://github.com/hammerdick666/shuffle-playlist/releases/latest) and run it.
3. Start OBS and open **Docks > Shuffle 24/7 Playlist**. Drag the panel wherever you like.

Prefer a manual install? Download the `.zip` from the release and extract its contents into
`C:\ProgramData\obs-studio\plugins\shuffle-24-7-playlist\` (create the folders if needed).

## Quick start

1. Click **Add files** or **Add folder**, or drag videos onto the dock.
2. Click **Start**, or just start streaming if "Start/stop with the stream" is ticked.
   A media source named **Shuffle Playlist** is created in your current scene and scaled to fit your canvas.
3. To show it in other scenes: right-click the scene, choose **Add > Source > Add Existing**, and pick *Shuffle Playlist*.

## Changing the playlist while you are live

| Action | How |
| --- | --- |
| Add videos | **Add files**, **Add folder**, or drag and drop onto the dock |
| Remove videos | Select them, then **Remove**, the Delete key, or right-click > **Remove from library** |
| Play something sooner | Select it, then **Play next** |
| Apply a new gap setting right away | **Reshuffle** |

New videos are slotted into random positions in the current shuffle. Removed videos leave the queue
immediately. If you remove the video that is playing, it finishes and then does not return.

## How the no-repeat shuffle works

Each cycle plays every video once, in random order. The **minimum gap** slider sets how many other videos
must play before any video can return, as a percentage of your library. For example, with 40 videos and a 60% gap,
at least 24 other videos play before a video can repeat. This is enforced across cycles too, so the end of one
pass never replays the start of the last one.

The gap can never exceed your library size minus one, so a small library limits it. For a stream that never feels
repetitive, aim for 30 or more videos.

## Tips for a 24/7 stream

- Keep the *Shuffle Playlist* source in the scene that is live. Playback is monitored while the source is active.
- Use videos with similar resolution, frame rate and codec for the smoothest transitions.
- Turn on auto-reconnect in OBS: **Settings > Advanced > Network**.
- Keep your PC from going to sleep, and check your streaming platform's rules on 24/7 and pre-recorded content.

## Where settings are stored

`%APPDATA%\obs-studio\plugin_config\shuffle-24-7-playlist\shuffle-playlist.json`

## Troubleshooting

- **The dock is missing.** Make sure you are on OBS Studio 30 or newer, then look in the **Docks** menu.
  If it is still not there, open **Help > Log Files > View Current Log** and search for "shuffle".
- **My library is empty after a restart.** Saved paths must still exist. External or network drives need to be connected before OBS starts.
- **A video is skipped.** The file is missing or OBS could not open it. Check it plays in a normal media player.

Found a bug? Please [open an issue](https://github.com/hammerdick666/shuffle-playlist/issues) and include the relevant lines from your OBS log.

## Building from source

This project is based on the official [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate).
Pushing to this repository runs a GitHub Actions build for Windows. To publish a release, open the
**Actions** tab, choose **Build and Release**, click **Run workflow**, and enter a version tag such as `v1.0.0`.

To build locally you need Visual Studio 2022 (Desktop C++), CMake and Git:

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64 --config RelWithDebInfo
```

## License

Released under the [GNU General Public License v2.0](LICENSE), the same license as OBS Studio.
