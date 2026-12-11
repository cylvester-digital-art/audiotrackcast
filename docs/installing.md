# Installing the AudioTrackCast plugin

Ready-to-use plug-ins are in this repository's [`builds/`](../builds/) folder.
Nothing has to be compiled.

| System | Files | Formats |
|---|---|---|
| macOS 11 or newer (Apple Silicon and Intel) | `builds/macOS/AudioTrackCast.vst3`, `builds/macOS/AudioTrackCast.component` | VST3, Audio Unit |
| Windows 10 or 11 (64-bit) | `builds/Windows/AudioTrackCast.vst3` | VST3 |

[`builds/README.md`](../builds/README.md) lists which version they are.

## 1. Get the files

Either:

- On the repository's GitHub page, click **Code → Download ZIP** and unzip it,
  or
- `git clone` the repository.

Then open the `builds` folder for your system.

Later releases will also be published as separate zips on the repository's
**Releases** page; they contain the same plug-ins.

## 2. Install

### macOS

1. Copy what your DAW needs (both is fine):
   - `AudioTrackCast.vst3` to `~/Library/Audio/Plug-Ins/VST3/`
   - `AudioTrackCast.component` to `~/Library/Audio/Plug-Ins/Components/`
     (Logic Pro, GarageBand, MainStage)

   In Finder: **Go → Go to Folder…**, paste the path, and drag the file in.
   Create the folder if it does not exist.
2. The plug-ins are not code-signed with an Apple developer certificate. If
   you downloaded them with a browser (Download ZIP), macOS blocks them until
   you allow them once. Run this in **Terminal**:

   ```bash
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/AudioTrackCast.vst3 ~/Library/Audio/Plug-Ins/Components/AudioTrackCast.component
   ```

   (Not needed after `git clone`. Running it anyway does no harm.)
3. Restart your DAW or rescan plug-ins.

### Windows

1. Copy the whole `AudioTrackCast.vst3` folder to
   `C:\Program Files\Common Files\VST3\` (Windows asks for administrator
   permission).
2. Restart your DAW or rescan plug-ins.

The plug-in is not code-signed. If Windows warns about it, choose
**More info → Run anyway** or **Keep**.

## DAW notes

- **Ableton Live:** Settings → Plug-Ins → enable *VST3 Plug-In System Folders*,
  then Rescan.
- **REAPER:** Preferences → Plug-ins → VST → Re-scan.
- **Cubase / Nuendo / Studio One / Bitwig / FL Studio:** pick up the standard
  VST3 folder automatically; rescan if needed.
- **Logic Pro / GarageBand / MainStage:** use the Audio Unit. If AudioTrackCast
  doesn't show up, restart the Mac once (or run
  `killall -9 AudioComponentRegistrar`) and check Logic's Plug-in Manager.
  Insert it as an Audio FX on the track; it is listed under **CYLVESTER**.

## First use

Insert **AudioTrackCast** on a track. It starts in **Local network** mode:
phones on the same Wi-Fi scan the QR code. When your system asks whether your
DAW may use the local network or accept incoming connections, allow it
([local-network.md](local-network.md#first-use-allow-network-access)).

For phones anywhere, switch **Mode** to **Internet** and paste your relay
address or connect code into the **Relay server** field. You need a relay for
that: your own ([deploy-cloudflare.md](deploy-cloudflare.md)) or someone else's.

## Updating

1. Get the new files ([step 1](#1-get-the-files)).
2. Quit the DAW.
3. Replace the old files with the new ones in the same folders
   ([step 2](#2-install)). On macOS, run the `xattr` command again.
4. Start the DAW. Some DAWs need a plug-in rescan.

Projects keep their links, relay, password and settings, so printed QR codes
keep working. Presets and the language choice are kept too. If you run your
own relay, update it as well when the release notes say the relay changed
([deploy-cloudflare.md](deploy-cloudflare.md#updating)); plugin and relay of
neighbouring versions work together.

## Uninstall

Delete `AudioTrackCast.vst3` and `AudioTrackCast.component` from the folders
above.
