import os
import glob
import re

plugins = ['Glow', 'VHSDrift', 'Crush', 'SubPump', 'Widen', 'Space', 'Vintage', 'Smear', 'Throb', 'Pluck', 'Bite']

results_md = \"\"\"# VibeKnobs Performance Baseline

| Plugin | Est. CPU Usage (% per block) | Latency (samples) |
|--------|------------------------------|-------------------|
\"\"\"

for p in plugins:
    results_md += f\"| {p} | TODO | 0 |\\n\"
    
with open('PERFORMANCE.md', 'w') as f:
    f.write(results_md)
