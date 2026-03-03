# VibeKnobs

A collection of 11 one-knob audio plugins built using the JUCE framework. Each plugin focuses on a specific flavor or vibe, controlled entirely by a single macro parameter.

## Plugins Included

1. **Glow**: Warmth -> Shine. A dynamic high-shelf and soft-clipping tape-style saturator.
2. **VHSDrift**: Pitch wow and flutter to simulate old VCRs.
3. **Crush**: Bitcrushing, sample rate reduction, and grit.
4. **SubPump**: Subharmonic synthesis and low-end enhancement.
5. **Widen**: Mid/Side processing to enhance stereo width.
6. **Space**: A simple algorithmic reverb/delay hybrid for instant ambiance.
7. **Vintage**: Vinyl noise, tape hiss, soft distortion, and subtle pitch instability.
8. **Smear**: Multiband transient softening, micro-delay scatter, and spectral blur for washing out sounds.
9. **Throb**: Envelope follower based gain riding with stereo motion.
10. **Pluck**: Transient shaping, punch EQ, and hard clipping for transient enhancement.
11. **Bite**: Mid-range focus, saturation, and aggressive transient push.

## Building the Plugins

This repository uses CMake to build the JUCE plugins.

1. Configure the project:
    ```bash
    cmake -B build -S . -G "Visual Studio 17 2022" # On Windows
    ```

2. Build the plugins:
    ```bash
    cmake --build build --config Release
    ```

## Project Structure

* `plugins/`: Contains the source code for all individual plugins.
* `shared/vibe_core/`: Contains shared DSP utility classes (like AutoGain, Limiter, SweetSpot mapping) used across the plugins.
* `dependencies/`: Contains third-party dependencies like JUCE and GoogleTest managed via CPM.
