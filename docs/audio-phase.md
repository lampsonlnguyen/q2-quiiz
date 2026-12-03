# Audio quiz foundation

The library adapter now supports QZ_TITLE questions with a local audio_path and four distinct title choices. It reads the firmware database without modifying it, excludes cue slices, podcasts, audiobooks and missing/nonregular files, and returns QZ_UNAVAILABLE for schemas without the necessary columns. Existing artist and album modes are unchanged.

Reference: DiamondBond/q2-mixtape src/lib.c, src/scan.c and src/mixtape.h; Q2 Pod patch/addon.c. The firmware supports audio=1 with a device argument and optional software volume, or audio=2 with a dynamic ownership handshake. Do not enable ownership until a playback backend is connected and tested. Mixtape confirms /usr/bin/ffmpeg is available on supported firmware, but does not establish an ALSA playback path by itself.

Next: implement bounded decode and PCM output, handle device/volume arguments and stop on answer, timeout, Back and signals. Add UI selection and replay only after backend validation. No network required.
