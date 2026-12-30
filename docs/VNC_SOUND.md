# Sound over VNC

VNC sends the picture, keyboard and mouse, but no sound. If you play on a Linux computer that you look at with VNC, the [battle sounds](../rules/GR-077-battle-sounds-and-contact-pictures.md) stay there. `./build_and_run.sh --vnc-sound` sends them to the computer in front of you instead, through SSH.

This is optional and off by default. The game itself is built the same way with and without it.

```
Linux: game --> port 4713 --> SSH tunnel --> port 4713 --> PulseAudio --> speakers :Mac
```

You need SSH access to the Linux computer. This page is for a Mac in front of you and Debian, Ubuntu or Mint running the game.

## 1. Prepare the Mac, once

Install PulseAudio with Homebrew:

```sh
brew install pulseaudio
```

Let it accept sound from this Mac only, which is where the tunnel ends. If you already have a `~/.config/pulse/default.pa`, add only the `load-module` line to it; otherwise:

```sh
mkdir -p ~/.config/pulse
cat > ~/.config/pulse/default.pa <<EOF
.include $(brew --prefix)/etc/pulse/default.pa
load-module module-native-protocol-tcp listen=127.0.0.1 port=4713 auth-anonymous=1
EOF
brew services restart pulseaudio
```

It now also starts when you log in. `brew services stop pulseaudio` ends that.

## 2. Connect, each time

On the Mac, open one tunnel for the picture and the sound, and leave it open:

```sh
ssh -o ExitOnForwardFailure=yes -L 5901:localhost:5901 -R 4713:127.0.0.1:4713 USER@LINUX-COMPUTER
```

5901 is VNC display `:1`; use 5902 for `:2`, and so on. Then connect TigerVNC Viewer to `localhost:5901`, or Screen Sharing to `vnc://localhost:5901`.

## 3. Play

In a terminal on the VNC desktop:

```sh
./build_and_run.sh --vnc-sound
```

The first time it also installs `libpulse0` and `pulseaudio-utils`. It says `Sound goes to tcp:127.0.0.1:4713` when the Mac answers, and warns when it does not; the game starts either way. The option works together with the others, for example `--side=blue`.

To start a game that is already built, without updating it:

```sh
PULSE_SERVER=tcp:127.0.0.1:4713 ./build/sim_client
```

## When something goes wrong

| Problem | What to do |
|---|---|
| `No sound server answers` | Is the tunnel open? On the Mac, `pactl -s tcp:127.0.0.1:4713 info` should answer; if not, repeat step 1 |
| `remote port forwarding failed for listen port 4713` | Another tunnel, or a sound server on the Linux computer, uses the port. Close it, or use `-R 4714:127.0.0.1:4713` and start with `PULSE_SERVER=tcp:127.0.0.1:4714 ./build_and_run.sh --vnc-sound` |
| It connects, but nothing is heard | Try `PULSE_SERVER=tcp:127.0.0.1:4713 paplay assets/sounds/explosion.wav` on Linux. If you hear that, turn on **Panels > Staff Messages > Battle Sounds** (Advanced Controls) in the game. If not, check the output in the Mac's sound settings |
| The sound stopped when the tunnel closed | The game goes on without sound. Open the tunnel again and restart the game |
| The sound comes a little late | Normal; it depends on the network |

## Good to know

- Only the game's sounds go to the Mac, not those of other programs. The alarm beep of **Sound for Missiles and Own Damage** comes from the desktop, not through this, and may stay silent.
- While the tunnel is open, every user of the Linux computer can use the Mac's PulseAudio, perhaps with its microphone. Do not use this on a computer you share with people you do not trust. Nothing is open to the network: both ends listen on `127.0.0.1` only.
- `PULSE_SERVER` may name any other PulseAudio or PipeWire server; `--vnc-sound` then uses that one.
