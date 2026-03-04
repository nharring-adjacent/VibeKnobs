#include <vhsdrift_plugin/vhsdrift_plugin.h>
#include <gtest/gtest.h>
#include <vibe_core/vibe_core.h>

namespace vibe_knobs {
TEST(AudioProcessor, Foo) {
  PluginProcessor processor{};
}

TEST(AudioProcessor, Performance) {
    PluginProcessor processor{};
    
    // Simulate typical DAW usage: 48kHz, 256 sample buffer
    auto results = testing::PerformanceTester::runPerformanceTest(
        processor, 
        48000.0, 
        256, 
        1000  // Process 1000 blocks to get a good average
    );
    
    // Print the results for visibility when running CTest/GTest
    std::cout << "\n[ PERF     ] " << results.toString().toStdString() << "\n";
    
    // Fail if CPU usage is outrageously high (e.g., > 15% for a simple 1-knob plugin)
    // 256 samples @ 48kHz = 5.33ms block duration
    // 15% of 5.33ms = 0.8ms per block limit
    EXPECT_LT(results.estimatedCpuPercentage, 15.0) << "Plugin is using too much CPU!";
}

}  // namespace vibe_knobs
