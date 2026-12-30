# Multiview grid player

Plays a grid of up to four live channels on a TV through a Raspberry Pi 2. The
Pi can decode only one stream, so a server combines the channels and serves the
web page that picks them. This folder is the Pi's half.

The server's half is the `multiview` service in the `server-buildout` repo:
`ansible/roles/media/files/multiview/`, described in its `OPERATIONS.md`.

## Install

On Raspberry Pi OS Lite with `mpv`, copy `player/multiview-player` to
`~/multiview/` and `player/multiview-player.service` to
`~/.config/systemd/user/`. The service file holds the server's address. Then:

```sh
sudo loginctl enable-linger $USER     # start at boot, without logging in
systemctl --user enable --now multiview-player
journalctl --user -u multiview-player -f
```

For a minute after the Pi comes on, a QR code for the web page shows in the
lower right corner.
Nothing plays until someone picks a channel or a grid there.

mpv's display options in the script matter: on a Pi 2, only sending the
decoder's frames straight to the display's primary plane avoids dropped frames.
