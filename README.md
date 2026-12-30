# Multiview

**Watch several live TV and IPTV streams at once, in a grid.**

![Multiview playing Big Buck Bunny next to three live HDHomeRun channels](docs/screenshot.jpg)

Multiview is a small native app for [Omarchy](https://omarchy.org). Point it at
an HDHomeRun tuner and pick channels from its lineup, or paste any stream URL:
HTTP, HLS (`.m3u8`), RTSP, or UDP. Every tile plays live. Audio follows the
tile you focus, and the whole grid is driven from the keyboard.

## Features

- **HDHomeRun built in.** Finds the tuner's name, channel lineup, and how
  many tuners are busy. Search channels by number or name, and flip through
  them with `PgUp`/`PgDn`.
- **M3U playlists.** Add an IPTV server's playlist, such as Dispatcharr's
  `/output/m3u`, and its channels join the tuner's in the picker.
- **Send to TV.** With a Multiview server at home, one key puts the grid
  you arranged on the TV. Its channels, logos, saved grids and Jellyfin
  library show up here too.
- **Any stream.** Paste an IPTV, HLS, RTSP, or UDP URL next to your antenna
  channels.
- **Asks first.** Opens with a menu: one channel, a new grid, the last one, or
  a saved one. Nothing plays or takes a tuner until you choose.
- **A grid that fits.** Tiles lay themselves out for 1 to 9+ streams and
  center a short last row. Maximize any tile with `Space`.
- **Re-arrange freely.** Drag a tile onto another to swap them, or use
  `Shift` + arrows. Streams keep playing through the move.
- **Presets.** Save the current grid under a name, load it later, and mark one
  as the default that opens at launch.
- **Built for weak GPUs too.** Each tile is a libmpv player that decodes on
  the GPU with VA-API and deinterlaces broadcast 1080i.
- **Smooth internet channels.** IPTV arrives in bursts, so a channel saves up
  about 10 seconds before it plays, and the largest picture on offer is used.
- **Recovers on its own.** A dropped stream or a busy tuner is shown on the
  tile in plain words, and the tile reconnects by itself.
- **Feels like Omarchy.** Follows the theme's accent color, window rounding,
  and language live.

## Install

On Omarchy (or Arch with Hyprland):

```sh
git clone https://github.com/rmoore2112/multiview.git
cd multiview
bin/install
```

`bin/install` builds an Arch package and installs it, so **Multiview** shows
up in the app launcher (`Super + Space`). It depends on `qt6-base`,
`qt6-declarative`, `qt6-wayland`, and `mpv`, all of which Omarchy ships.

## Getting started

1. Open Multiview and choose **One channel** or **New grid**.
2. Enter your HDHomeRun's address at the top of the picker if it isn't
   `192.168.7.20`.
   To add an IPTV playlist, enter its M3U URL in the field below.
3. Type a channel number or name and press `Enter`. A new grid keeps asking
   until you click **Done** or press `Esc`; `A` adds more tiles later.
4. Press `P`, name the grid, and press `Enter` to keep it as a preset.

## The Multiview server

This is optional. The server builds one picture out of up to four channels
for a small player on the TV, such as a Raspberry Pi. Enter its address at the
top of the picker (the port is 8791 unless you add one), and:

- The picker lists the server's channels with their logos, and a **Movies &
  shows** tab with Jellyfin's library (`Ctrl+Tab` switches). A video starts
  where it was left, and its place is kept for every other player.
- Channels still arrive in full quality and are decoded here, but they come
  through the server. A channel that is on both screens uses one tuner.
  Tiles you added earlier by the tuner's or playlist's own address move over
  by themselves.
- `T`, or **Send to TV** at the top left while the mouse moves, puts the grid
  on the TV with the focused tile's sound. Sound stops here, and videos carry
  on over there; `M` and `Shift+Space` bring them back.
- Presets can be shared with the TV and its web page. A shared one holds up to
  four channels and can't be the default.

## Keyboard shortcuts

| Key | Action |
| --- | --- |
| `A` | Add a channel or stream |
| `N` | Back to the start menu |
| `Enter` / `C` | Change the focused tile's channel |
| `PgUp` / `PgDn` (or `]` / `[`) | Next or previous channel |
| `Space` | Maximize the focused tile (double-click works too) |
| Arrows / `HJKL` | Move focus; audio follows it |
| `Shift` + Arrows | Swap the focused tile with its neighbor |
| Drag a tile | Drop it on another tile to swap them |
| `1` – `9` | Focus a tile |
| `X` / `Delete` | Remove the focused tile |
| `P` / `Ctrl+S` | Presets: save, load, or set the default |
| `T` | Send the grid to the TV |
| `Shift` + `Space` | Pause or play a video |
| `,` / `.` | Skip a video 10 seconds back or 30 ahead |
| `G` | Show or hide channel logos |
| `M` | Mute |
| `-` / `=` | Volume down or up |
| `F` | Fullscreen |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo or redo |
| `?` | Show the shortcuts |
| `Q` | Quit |

## Presets

Press `P` to name the current grid and save it, or to load a saved one.
Saving under an existing name replaces it, and the panel warns you first.
Mark one preset as the default and Multiview opens with it every time;
without a default, it opens with the start menu, where **Carry on** brings back
whatever was on screen when you quit. Loading a
preset can be undone with `Ctrl+Z`, and deleting one takes two clicks.

## HDHomeRun notes

- Each tile on an HDHomeRun channel uses one of the tuner's tuners. The
  picker shows how many are busy, and a tile says so when none are free.
- ATSC 3.0 channels marked *Encrypted* use DRM and can't be played.
- ATSC 3.0 channels with AC-4 audio play without sound, because FFmpeg has no
  AC-4 decoder yet.

## Command line

The same binary answers a few commands without opening a window, for
scripts and agents:

```sh
multiview lineup  [--json]   # the tuner's channels
multiview status  [--json]   # the tuner, busy tuners, and the saved grid
multiview presets [--json]   # saved presets and which one opens at launch
```

`lineup` and `status` take `--address <host>` to ask a different tuner. A
command that fails exits 1 with the error on stderr.

## Configuration

Settings, the current grid, and presets live in
`~/.config/multiview/multiview.json`. The file is written atomically, so a
crash never leaves it half-written.

## Development

```sh
bin/build   # builds build/multiview
bin/test    # runs the Qt Test suite offscreen
```

Multiview is C++17/20 and Qt Quick, built with qmake into a single binary:

| File | Role |
| --- | --- |
| `src/mpvitem.cpp` | One tile's player: libmpv drawn into Qt Quick through mpv's OpenGL render API |
| `src/hdhomerun.cpp` | Talks to the tuner's `discover.json`, `lineup.json`, and `status.json` |
| `src/playlist.cpp` | Loads channels from an M3U playlist |
| `src/server.cpp` | Talks to the Multiview server: channels, library, shared grids, and sending to the TV |
| `src/backend.cpp` | The grid model, undo/redo, presets, and saving |
| `src/cli.cpp` | The command-line commands |
| `src/theme.cpp`, `src/translator.cpp` | Follow Omarchy's theme and language |
| `src/*.qml` | The window, tiles, channel picker, library, presets, and shortcut overlay |

## License

[MIT](LICENSE). The theme and language handling and the project layout are
adapted from Omacut and Monologue by David Heinemeier Hansson (MIT).
