import os
import glob

plugins = ['VHSDrift', 'Crush', 'SubPump', 'Widen', 'Space', 'Vintage', 'Smear', 'Throb', 'Pluck', 'Bite']

for p in plugins:
    path = f'plugins/{p}/test/source/{p}ProcessorTest.cpp'
    with open(path, 'r') as f:
        content = f.read()
    
    if 'vibe_core' not in content:
        # insert include
        lines = content.split('\n')
        # find last include
        last_inc = -1
        for i, l in enumerate(lines):
            if l.startswith('#include'):
                last_inc = i
        lines.insert(last_inc + 1, '#include <vibe_core/vibe_core.h>')
        
        # Add performance test
        perf_test = f'''
TEST(AudioProcessor, Performance) {{
    PluginProcessor processor{{}};
    
    // Simulate typical DAW usage: 48kHz, 256 sample buffer
    auto results = testing::PerformanceTester::runPerformanceTest(
        processor, 
        48000.0, 
        256, 
        1000  // Process 1000 blocks to get a good average
    );
    
    // Print the results for visibility when running CTest/GTest
    std::cout << \"\\n[ PERF     ] \" << results.toString().toStdString() << \"\\n\";
    
    // Fail if CPU usage is outrageously high (e.g., > 15% for a simple 1-knob plugin)
    // 256 samples @ 48kHz = 5.33ms block duration
    // 15% of 5.33ms = 0.8ms per block limit
    EXPECT_LT(results.estimatedCpuPercentage, 15.0) << \"Plugin is using too much CPU!\";
}}
'''
        
        # insert before the last closing brace
        # We assume the last line or close to last is }  // namespace vibe_knobs
        for i in range(len(lines)-1, -1, -1):
            if lines[i].startswith('}  // namespace vibe_knobs') or lines[i].startswith('} // namespace vibe_knobs'):
                lines.insert(i, perf_test)
                break
                
        with open(path, 'w') as f:
            f.write('\n'.join(lines))
