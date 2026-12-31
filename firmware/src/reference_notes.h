#pragma once
#include <stdint.h>

namespace seed {

// Generated original exercise tables; legacy symbols are compatibility identifiers.
struct ReferenceNote { unsigned char step, midi; };

constexpr uint64_t houseSteps[] = {0x1111, 0x1010, 0x1010, 0x4444, 0x0404, 0x4040, 0x0808, 0x1111, 0x0101, 0x0001};
constexpr uint64_t garageSteps[] = {0x0101, 0x1010, 0x1010, 0x4444, 0x0404, 0x4040, 0x0808, 0x0101, 0x0101, 0x0001};
constexpr uint64_t psytranceSteps[] = {0x1111, 0x1010, 0x1010, 0x4444, 0x0404, 0x4040, 0x0808, 0x2222, 0x0101, 0x0001};
constexpr uint64_t subcultureKickSteps = 0x1111111111111111ULL;

constexpr ReferenceNote subcultureBass[] = {{1, 45}, {17, 45}, {33, 45}, {49, 45}};

constexpr ReferenceNote subcultureLead[] = {{1, 60}, {17, 60}, {33, 60}, {49, 60}};

constexpr ReferenceNote subcultureLeadAlt[] = {{1, 67}, {17, 67}, {33, 67}, {49, 67}};

constexpr ReferenceNote subculturePad[] = {{1, 48}, {17, 48}, {33, 48}, {49, 48}};

} // namespace seed
