![X-Amp](docs/social-preview.jpg)

# X-Amp

**A music and video player for your Xbox, in the spirit of Winamp.** It is made for the sofa: everything is done with the controller, and the music fills the TV with visualizers.

![X-Amp playing music with the Clearwater visualizer](docs/screenshots/player.jpg)

> X-Amp is in testing. It runs on Xbox Series X|S in **Developer Mode** and on **Windows 10/11** PCs (x64).

**[Download the latest version](https://github.com/marcelofrau/x-amp/releases)**

X-Amp checks GitHub for newer published releases (including beta releases) at
startup. If one is available, a notification appears and its version and the
releases page remain visible in Preferences. The check requires internet access;
updates are downloaded and installed manually.

## What it does

- **Plays your music and videos** from USB drives and the console's own storage.
- **39 visualizers** that move to the sound, with favorites and automatic switching.
- **Winamp skins:** 30 are included, and you can add your own `.wsz` files. There are six built-in themes too.
- **10-band equalizer** with presets.
- **Playlists** that are remembered, along with where you stopped.
- **Subtitles and audio tracks** for videos.
- **Lets the console rest:** the screen stays on while something plays. Pause or stop, and your Xbox can dim and sleep as usual.

## Visualizers

| | |
|---|---|
| ![Spaghettify](docs/screenshots/spaghettify.jpg) | ![Vapor](docs/screenshots/vapor.jpg) |
| ![Motocross](docs/screenshots/motocross.jpg) | ![Spines](docs/screenshots/spines.jpg) |
| ![Neon Harbor](docs/screenshots/neon-harbor.jpg) | ![Geiss](docs/screenshots/geiss.jpg) |
| ![Bokeh Dusk](docs/screenshots/bokeh-dusk.jpg) | ![Starfield](docs/screenshots/starfield.jpg) |

Press **left** or **right** on the D-pad to change visualizer, or open **Menu > Visualizer** to see them all. In that list:

| Button | Does |
|---|---|
| **A** | Use this one |
| **X** | Add to or remove from favorites |
| **Y** | Pick one at random |
| **LB / RB** | Change category |
| **View** | Switch visualizers automatically every so often |

## Install

Download the `.zip` from [Releases](https://github.com/marcelofrau/x-amp/releases) and extract it.

### On Xbox

Your console must be in [Developer Mode](https://learn.microsoft.com/windows/uwp/xbox-apps/devkit-activation).

1. On the Xbox, open **Dev Home** and turn on **Remote Access**. Note the address it shows.
2. On a PC or phone on the same network, open that address in a browser. It warns about the certificate: that is your own console, so go ahead.
3. Under **My games & apps**, choose **Add** and select the `.msix` file.
4. When asked for dependencies, add the files in the `Dependencies/x64` folder, then start the install.
5. Open X-Amp from Dev Home. To make the most of the console, set its type to **Game** in the app's details.

### On Windows

1. Double-click the `.cer` file and choose **Install Certificate > Local Machine > Trusted People**. Windows needs this because test versions are not signed by a store.
2. Install the files in `Dependencies/x64`, then double-click the `.msix`.

## Play something

1. Plug in a USB drive with your music.
2. Press **Menu** and choose **Open Files / USB**.
3. Go to a folder. **A** opens it or plays a file; **X** adds a file or a whole folder to the playlist.

On a fresh installation, a welcome track is added to the playlist.

## Controls

| Xbox controller | Keyboard | Does |
|---|---|---|
| **A** | Enter / Space | Play the selected track, or pause |
| **B** | S | Stop, or leave full screen (Esc) |
| **LB / RB** | Z / B | Previous / next track |
| **LT / RT** | | Rewind / fast-forward (hold to go faster) |
| **D-pad up / down** | Up / Down | Move through the playlist; volume in full screen |
| **D-pad left / right** | Left / Right | Change visualizer |
| **Right stick** | | Volume |
| **Press left stick** | M | Mute |
| **View** | F / F11 | Full screen |
| **Menu** | F4 | Menu |

More on the keyboard: **O** open files, **G** visualizers, **E** equalizer, **P** next equalizer preset, **T** next theme.

## Your own Winamp skins

Put `.wsz` files in a folder called `x-amp\skins` on the USB drive (the one the Xbox shows as `E:`) and choose the skin under **Menu > Theme**. The skin size can be changed in **Preferences**.

## What it plays

- **Music:** MP3, FLAC, AAC/M4A, OGG, Opus, WAV, WMA, AIFF, ALAC, APE, WavPack, DSD and many more.
- **Video:** MP4, MKV, WebM, AVI, MOV, WMV, TS and others.
- **Subtitles:** SRT, VTT and ASS/SSA, next to the video or inside it.

**Not yet:** MIDI, tracker modules (MOD, XM, S3M, IT), chiptunes from old consoles, and picture subtitles from Blu-ray and DVD.

## Good to know

- Test versions have a diagnostics page, open to your home network on port 8765. It shows what is playing, the files and the logs, and accepts simple commands. Use X-Amp on a network you trust.
- Something wrong? [Open an issue](https://github.com/marcelofrau/x-amp/issues) and say which version you have (it is at the bottom of Preferences), what you were playing and which visualizer was on.

## Build it yourself

You need Visual Studio 2022 with the C++ and UWP tools, and PowerShell 7.

```powershell
pwsh ./scripts/build.ps1 -Configuration Release   # build and run the tests
pwsh ./scripts/package.ps1                        # make the installer
pwsh ./scripts/run.ps1                            # register and launch locally (Developer Mode)
```

See [Build](docs/BUILD.md), [Xbox deployment](docs/DEPLOY-XBOX.md) and the rest of the [documentation](docs/README.md).

## Thanks and license

X-Amp is free software under the [GPL-3.0](LICENSE).

- The Pulsr visualizers are [pulsrweb](X-Amp/Assets/pulsr/pulsrweb-LICENSE.txt)'s own, drawn with [three.js](X-Amp/Assets/pulsr/three-LICENSE.txt) (both MIT).
- 23 visualizers come from its sibling, [X-Files](https://github.com/marcelofrau/x-files-uwp).
- Playback by [FFmpeg](https://ffmpeg.org), interface by [Dear ImGui](https://github.com/ocornut/imgui).

Winamp is a trademark of its owner. X-Amp is not affiliated with it.
