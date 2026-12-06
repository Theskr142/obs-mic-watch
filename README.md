# OBS Mic Watch

A guest can sound fine in OBS while the interviewer's microphone has stopped delivering audio. Mic Watch gives the operator a small Windows status panel that tells a quiet microphone from one that has stopped supplying samples.

![Actual OBS Mic Watch panel during the synthetic demo, showing quiet input, recovery, missing samples and mixer mute. Playback is accelerated.](demo/demo.gif)

| What the panel says | What OBS observed |
| --- | --- |
| Watching both inputs | Both sources supplied samples recently. Either speaker may be listening quietly. |
| Mic very quiet while the other side is active | New mic samples kept arriving at a low level while the second source had activity. A mute switch or a person listening can both look like this. |
| No fresh microphone samples | OBS received no new microphone audio blocks for two seconds. Check the input device and source. |
| Microphone muted in OBS | The microphone source's OBS mixer mute is on. |

The panel also identifies a missing source, a muted second source, or a second source that stopped supplying samples. It measures audio in memory. The watcher creates no recordings, changes no mixer controls, and requires no account or network connection.

## Install on Windows x64

1. Download **obs-mic-watch-windows-x64.zip** from [Releases](https://github.com/Theskr142/obs-mic-watch/releases). Extract the whole folder. The release includes the helper DLL and demo audio.
2. In OBS Studio, open **Tools → Scripts**, click **+**, and choose **mic-watch.lua**. Keep **detector.lua** and **mic-watch.dll** beside it.
3. Select two different OBS audio sources. Choose your microphone first and your guest or application audio second. If both voices arrive in one mixed source, the watcher cannot distinguish them.
4. Leave **Show floating status panel** enabled. The panel opens after both sources are selected. Drag it by its title bar. You can enable **Watch only while recording** after trying the demo. Status changes also appear in the OBS script log.

The panel is a desktop window. A full-display capture can include it. Place it outside the captured area when needed.

## Try the 30-second demo

The two WAVs are generated tones. You can leave OBS audio monitoring off and watch the panel without playing them through your speakers.

1. In a separate test scene collection, add **demo/microphone.wav** and **demo/other-speaker.wav** as two visible **Media Sources** in the same active scene. Enable **Loop** on the other speaker only. Keep both OBS mixer entries unmuted.
2. Choose them in the script. Use the default 12-second quiet interval and turn off **Watch only while recording**. If the script is absent in the test collection, add it through **Tools → Scripts**.
3. Restart the microphone Media Source with its media controls. Read time from that restart.

| Approximate time | Microphone file | Expected panel |
| --- | --- | --- |
| 0–3 s | Pulsed tone | Watching both inputs |
| 3–15 s | Digital silence, still sending samples | Watching both inputs while the quiet timer runs |
| 15–19 s | Silence continues, other source is active | Mic very quiet while the other side is active |
| 19–23 s | Pulsed tone returns | Watching both inputs |
| About 25 s | Microphone file has ended, other file keeps looping | No fresh microphone samples |

To see a third case, restart the microphone file and click its mute button in the OBS mixer. The panel should say **Microphone muted in OBS**. Remove the test scene collection when you're done.

## What the warning proves

The Windows helper observes audio blocks from the selected OBS sources. A delivered block of zeros is a valid sample. The default quiet warning requires roughly 12 seconds below −45 dBFS on the mic plus at least two seconds of recent activity above −40 dBFS on the second input. The missing-samples timer runs independently of either input's volume.

Some devices or capture drivers keep delivering zeros after a disconnect. That produces the quiet warning when the other side is active. The watcher cannot diagnose the physical cause or verify which tracks were written into a recording. Check an actual recording to verify track routing.

## Build and test

The release was tested in 64-bit OBS Studio 33.0.1 on Windows with the included Media Sources. The panel screenshots above came from that run. The test also restarted the microphone source after it ended, muted it in the OBS mixer, and unmuted it. Other OBS versions and physical headset disconnections have not been verified.

- From a Windows source checkout with Zig on PATH, run **.\build.ps1**. The release uses Zig 0.14.1. The script also accepts a compiler path through **-Zig**.
- Generate the two demo WAVs with **python demo/make_audio.py**. The generator uses the Python 3 standard library.
- From the repository root, run **lua tests/detector_test.lua**. The tests cover quiet audio, both speakers being silent, missing callbacks, a muted or removed source, recovery, and a long timer interruption.

## License

GPL-2.0-or-later. You may redistribute and modify this project under version 2 of the GNU General Public License or, at your option, any later version. See [LICENSE](LICENSE).
