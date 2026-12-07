#pragma once

#include <cstdint>
#include <cstring>
#include "../Event.h"

namespace mdma {

class ModMatrix {
public:
    static constexpr size_t MAX_SLOTS = 8;

    ModMatrix() : slots_(), slot_count_(0) {
        clear();
    }

    void clear() {
        for (auto& slot : slots_) slot = ModSlot();
        slot_count_ = 0;
    }

    // Add or update a modulation slot
    // Returns slot index (0..7) or 255 if full
    uint8_t set_slot(uint8_t src, uint8_t dst, int16_t amount, uint8_t curve = 0) {
        // Check if slot already exists for this src/dst
        for (size_t i = 0; i < slot_count_; ++i) {
            if (slots_[i].src == src && slots_[i].dst == dst) {
                slots_[i].amount = amount;
                slots_[i].curve = curve;
                return static_cast<uint8_t>(i);
            }
        }
        // Find empty slot
        if (slot_count_ < MAX_SLOTS) {
            slots_[slot_count_] = ModSlot(src, dst, amount, curve);
            return static_cast<uint8_t>(slot_count_++);
        }
        return 255; // Full
    }

    // Remove a slot
    void remove_slot(uint8_t index) {
        if (index < slot_count_) {
            for (size_t i = index; i < slot_count_ - 1; ++i) {
                slots_[i] = slots_[i + 1];
            }
            slots_[slot_count_ - 1] = ModSlot();
            slot_count_--;
        }
    }

    // Get slot
    const ModSlot* get_slot(uint8_t index) const {
        if (index < slot_count_) return &slots_[index];
        return nullptr;
    }

    size_t get_slot_count() const { return slot_count_; }

    // Process modulation: apply all slots to destinations
    // sources: array of 16 modulation source values (Q15)
    // dests: array of 16 destination values (Q15) - modified in place
    void process(const int16_t* sources, int16_t* dests) const {
        for (size_t i = 0; i < slot_count_; ++i) {
            const ModSlot& slot = slots_[i];
            if (slot.src >= 16 || slot.dst >= 16) continue;

            int16_t src_val = sources[slot.src];
            int32_t amount = slot.amount; // Q15

            // Apply curve
            int32_t mod_val = 0;
            switch (slot.curve) {
                case 0: // Linear
                    mod_val = (src_val * amount) >> 15;
                    break;
                case 1: // Exponential (positive only)
                    if (src_val > 0) {
                        mod_val = ((src_val * src_val) >> 15) * amount >> 15;
                    }
                    break;
                case 2: // Logarithmic
                    if (src_val > 0) {
                        // Approximate log
                        mod_val = (32767 - ((32767 - src_val) * (32767 - src_val) >> 15)) * amount >> 15;
                    }
                    break;
                case 3: // S-curve
                    {
                        int32_t x = src_val;
                        int32_t x2 = (x * x) >> 15;
                        int32_t x3 = (x2 * x) >> 15;
                        mod_val = (3 * x2 - 2 * x3) * amount >> 15;
                    }
                    break;
            }

            // Add to destination (saturating)
            int32_t sum = static_cast<int32_t>(dests[slot.dst]) + mod_val;
            if (sum > 32767) sum = 32767;
            if (sum < -32768) sum = -32768;
            dests[slot.dst] = static_cast<int16_t>(sum);
        }
    }

    // Process single slot for real-time modulation
    int16_t process_slot(const ModSlot& slot, int16_t src_val) const {
        int32_t amount = slot.amount;
        int32_t mod_val = 0;

        switch (slot.curve) {
            case 0:
                mod_val = (src_val * amount) >> 15;
                break;
            case 1:
                if (src_val > 0) mod_val = ((src_val * src_val) >> 15) * amount >> 15;
                break;
            case 2:
                if (src_val > 0) mod_val = (32767 - ((32767 - src_val) * (32767 - src_val) >> 15)) * amount >> 15;
                break;
            case 3:
                {
                    int32_t x = src_val;
                    int32_t x2 = (x * x) >> 15;
                    int32_t x3 = (x2 * x) >> 15;
                    mod_val = (3 * x2 - 2 * x3) * amount >> 15;
                }
                break;
        }
        return static_cast<int16_t>(mod_val);
    }

    // Serialize to bytes (for storage)
    size_t serialize(uint8_t* buf, size_t max_size) const {
        size_t needed = 1 + slot_count_ * 4; // count + 4 bytes per slot
        if (max_size < needed) return 0;

        buf[0] = static_cast<uint8_t>(slot_count_);
        size_t idx = 1;
        for (size_t i = 0; i < slot_count_; ++i) {
            buf[idx++] = slots_[i].src;
            buf[idx++] = slots_[i].dst;
            buf[idx++] = static_cast<uint8_t>(slots_[i].amount >> 8);
            buf[idx++] = static_cast<uint8_t>(slots_[i].amount & 0xFF);
            buf[idx++] = slots_[i].curve;
        }
        return needed;
    }

    // Deserialize from bytes
    bool deserialize(const uint8_t* buf, size_t size) {
        if (size < 1) return false;
        uint8_t count = buf[0];
        if (count > MAX_SLOTS) return false;
        if (size < 1 + count * 5) return false;

        clear();
        size_t idx = 1;
        for (uint8_t i = 0; i < count; ++i) {
            ModSlot slot;
            slot.src = buf[idx++];
            slot.dst = buf[idx++];
            slot.amount = static_cast<int16_t>((buf[idx] << 8) | buf[idx + 1]);
            idx += 2;
            slot.curve = buf[idx++];
            slots_[slot_count_++] = slot;
        }
        return true;
    }

private:
    ModSlot slots_[MAX_SLOTS];
    uint8_t slot_count_;
};

} // namespace mdma