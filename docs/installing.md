# Installing the AudioTrackCast plugin

Download the zip for your system from the project's Releases page and unzip
it. The macOS zip contains `AudioTrackCast.vst3` and `AudioTrackCast.component` (Audio
Unit); the Windows zip contains `AudioTrackCast.vst3`.

## macOS (Apple Silicon and Intel)

1. Copy what your DAW needs (both is fine):
   - `AudioTrackCast.vst3` to `~/Library/Audio/Plug-Ins/VST3/`
   - `AudioTrackCast.component` to `~/Library/Audio/Plug-Ins/Components/`
     (Logic Pro, GarageBand, MainStage)

   In Finder: **Go → Go to Folder…** and paste the path.
2. The plugin is not code-signed, so macOS blocks it at first. Allow it once by
   running this in Terminal:

   ```bash
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/AudioTrackCast.vst3 ~/Library/Audio/Plug-Ins/Components/AudioTrackCast.component
   ```

3. Restart your DAW or rescan plug-ins.

## Windows

1. Copy the `AudioTrackCast.vst3` folder to `C:\Program Files\Common Files\VST3\`.
2. Restart your DAW or rescan plug-ins.

If Windows shows a SmartScreen warning for the downloaded zip, choose
**More info → Run anyway** / **Keep**. The plugin is not code-signed.

## DAW notes

- **Ableton Live:** Settings → Plug-Ins → enable *VST3 Plug-In System Folders*,
  then Rescan.
- **REAPER:** Preferences → Plug-ins → VST → Re-scan.
- **Cubase / Nuendo / Studio One / Bitwig / FL Studio:** pick up the standard
  VST3 folder automatically; rescan if needed.
- **Logic Pro / GarageBand / MainStage:** use the Audio Unit. If AudioTrackCast
  doesn't show up, restart the Mac once (or run
  `killall -9 AudioComponentRegistrar`) and check Logic's Plug-in Manager.
  Insert it as an Audio FX on the track.

## First use

Insert **AudioTrackCast** on a track. It starts in **Local network** mode: phones
on the same Wi-Fi scan the QR code. When your system asks whether your DAW may
use the local network or accept incoming connections, allow it
([local-network.md](local-network.md#first-use-allow-network-access)).

For phones anywhere, switch **Mode** to **Internet** and paste your relay
address or connect code into the **Relay** field. See the main README for the
rest.
