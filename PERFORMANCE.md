# VibeKnobs Performance Baseline

This document tracks the CPU performance and latency for each plugin.
Tests run using 1000 blocks of 256 samples @ 48kHz, measuring high-resolution timer ticks inside processBlock.

| Plugin | Est. CPU Usage (%) | Latency (samples) |
|--------|--------------------|-------------------|
| Space | 2.25% | 0 |
| VHSDrift | 2.23% | 0 |
| Throb | 1.47% | 0 |
| Vintage | 1.16% | 0 |
| SubPump | 1.13% | 0 |
| Crush | 1.08% | 0 |
| Glow | 1.05% | 0 |
| Bite | 0.88% | 0 |
| Pluck | 0.83% | 0 |
| Smear | 0.83% | 0 |
| Widen | 0.79% | 0 |

*Note: Est. CPU Usage is calculated as (Average time per processBlock / Duration of block in real time) * 100. For a 256 sample block at 48kHz, the block duration is ~5.33ms.*
