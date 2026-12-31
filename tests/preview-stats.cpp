#include "../tools/preview-stats.h"
#include <cassert>

int main() {
    const uint8_t a[] = {0,128,255,127,0,0,1,0};
    const uint8_t b[] = {255,127,0,128,0,0,255,255};
    const auto result = preview_stats::compare(a,b,4);
    const uint64_t energy = uint64_t(32768)*32768 + uint64_t(32767)*32767 + 1;
    assert(result.a.peak == 32768 && result.b.peak == 32768);
    assert(result.a.fullScale == 2 && result.b.fullScale == 2);
    assert(result.a.sumSquares == energy && result.b.sumSquares == energy);
    assert(result.changed == 3 && result.differencePeak == 65535);
    assert(result.differenceSquares == uint64_t(2)*65535*65535 + 4);
    preview_stats::print(result,4);
    const uint8_t quiet[] = {0,0,0,0,0,0,0,0};
    const auto same = preview_stats::compare(quiet,quiet,4);
    assert(!same.a.sumSquares && !same.b.sumSquares && !same.changed && !same.differencePeak);
    preview_stats::print(same,4);
    preview_stats::print(preview_stats::compare(quiet,b,4),4);
    preview_stats::print(preview_stats::compare(a,quiet,4),4);
}
