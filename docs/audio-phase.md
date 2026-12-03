# Audio quiz alpha

Name That Song uses the local read-only library and plays the first ten seconds of the chosen song. Play/Pause requests a replay without resetting the question clock. The native backend requests audio=2 ownership via /tmp/q2-quiiz.audio, waits for firmware output arguments, and streams 44.1 kHz signed 16-bit stereo from /usr/bin/ffmpeg into /usr/bin/q2video -s. No temporary audio file or full-song buffer is needed. Answer, timeout, Back, error and exit terminate the children and request music restoration. Older firmware without audio2 cannot play clips and times out safely. 

References: DiamondBond/q2-pod patch/addon.c (game_sound, sound_back, game_volume), patch/video.c (sink); DiamondBond/q2-mixtape src/scan.c and src/lib.c. Requires physical validation of ownership handoff, volume, wired/Bluetooth/USB output, replay and process cleanup. The first ten seconds are used instead of random seeks to avoid short-track failures; subsequent refinement should add duration-aware seeking. 

## Duration-aware clips and additional modes
Name That Artist and Name That Album use the same streaming backend. When the firmware duration cache has a matching size and modification time, choose a random offset that leaves ten seconds available. Unknown lengths fall back to the beginning; replay retains the same offset. The host checks now compile the audio backend, but do not exercise the device handshake.
