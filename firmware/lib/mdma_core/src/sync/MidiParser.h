#pragma once

#include <cstdint>
#include <cstring>
#include "SyncPkt.h"
#include "../Event.h"

namespace mdma {

// MIDI message parser for UART/BLE MIDI
class MidiParser {
public:
    MidiParser() : state_(State::Idle), running_status_(0), 
                   data_bytes_(0), expected_data_(0), sys_ex_(false) {}

    enum class State : uint8_t {
        Idle,
        Status,
        Data1,
        Data2,
        SysEx
    };

    // Feed a byte, returns true if a complete message was parsed
    // If true, msg_type and msg_data are filled
    bool feed(uint8_t byte, uint8_t& msg_type, uint8_t msg_data[3]) {
        // Real-time messages (0xF8-0xFF) can appear anywhere
        if (byte >= 0xF8) {
            msg_type = byte;
            msg_data[0] = msg_data[1] = msg_data[2] = 0;
            return true;
        }

        if (byte & 0x80) {
            // Status byte
            if (byte == 0xF0) {
                // SysEx start
                state_ = State::SysEx;
                sys_ex_ = true;
                sysex_buffer_[0] = byte;
                sysex_len_ = 1;
                return false;
            } else if (byte == 0xF7) {
                // SysEx end
                if (sys_ex_) {
                    sysex_buffer_[sysex_len_++] = byte;
                    // TODO: Handle SysEx
                    sys_ex_ = false;
                }
                state_ = State::Idle;
                return false;
            } else {
                // Channel message
                running_status_ = byte;
                state_ = State::Data1;
                data_bytes_ = 0;
                expected_data_ = get_data_bytes(byte);
                return false;
            }
        } else {
            // Data byte
            if (state_ == State::SysEx) {
                if (sysex_len_ < 256) sysex_buffer_[sysex_len_++] = byte;
                return false;
            }

            if (state_ == State::Idle) {
                // No running status - ignore
                return false;
            }

            if (data_bytes_ == 0) {
                msg_data[0] = byte;
                data_bytes_ = 1;
                if (expected_data_ == 1) {
                    // Complete
                    msg_type = running_status_ & 0xF0;
                    msg_data[1] = msg_data[2] = 0;
                    state_ = State::Idle;
                    return true;
                }
                state_ = State::Data2;
                return false;
            } else if (data_bytes_ == 1) {
                msg_data[1] = byte;
                data_bytes_ = 2;
                // Complete
                msg_type = running_status_ & 0xF0;
                msg_data[2] = 0;
                state_ = State::Idle;
                return true;
            }
        }
        return false;
    }

    // Convert parsed MIDI message to internal Event
    // Returns true if event generated
    bool to_event(uint8_t msg_type, const uint8_t msg_data[3], Event& event) {
        uint8_t channel = msg_type & 0x0F;
        uint8_t cmd = msg_type & 0xF0;

        switch (cmd) {
            case 0x90: // Note On
                if (msg_data[1] > 0) {
                    event = Event(EventType::NoteOn, channel, msg_data[0], msg_data[1]);
                    return true;
                } else {
                    // Note On with velocity 0 = Note Off
                    event = Event(EventType::NoteOff, channel, msg_data[0], 0);
                    return true;
                }
            case 0x80: // Note Off
                event = Event(EventType::NoteOff, channel, msg_data[0], msg_data[1]);
                return true;
            case 0xB0: // Control Change
                event = Event(EventType::SetParam, channel, msg_data[0], msg_data[1]);
                return true;
            case 0xC0: // Program Change
                event = Event(EventType::SetAlgo, channel, msg_data[0], 0);
                return true;
            case 0xE0: // Pitch Bend
                {
                    int16_t bend = (msg_data[1] << 7) | msg_data[0];
                    bend -= 8192; // Center at 0
                    event = Event(EventType::SetParam, channel, 0x7F, bend); // 0x7F = pitch bend
                    return true;
                }
            case 0xF0: // System messages
                switch (msg_type) {
                    case 0xF8: // Clock
                        event = Event(EventType::SyncClock, 0, 0, 0);
                        return true;
                    case 0xFA: // Start
                        event = Event(EventType::SyncStart, 0, 0, 0);
                        return true;
                    case 0xFB: // Continue
                        event = Event(EventType::SyncStart, 0, 0, 1); // 1 = continue
                        return true;
                    case 0xFC: // Stop
                        event = Event(EventType::SyncStop, 0, 0, 0);
                        return true;
                }
                break;
        }
        return false;
    }

    void reset() {
        state_ = State::Idle;
        running_status_ = 0;
        sys_ex_ = false;
    }

private:
    static uint8_t get_data_bytes(uint8_t status) {
        uint8_t cmd = status & 0xF0;
        if (cmd == 0xC0 || cmd == 0xD0) return 1; // Program Change, Channel Pressure
        if (cmd >= 0x80 && cmd <= 0xE0) return 2; // Note Off/On, Poly Pressure, CC, Pitch Bend
        return 0;
    }

    State state_;
    uint8_t running_status_;
    uint8_t data_bytes_;
    uint8_t expected_data_;
    bool sys_ex_;
    uint8_t sysex_buffer_[256];
    uint16_t sysex_len_;
};

// BLE MIDI codec (encodes/decodes MIDI packets for BLE MIDI service)
class BleMidiCodec {
public:
    // BLE MIDI uses a specific format:
    // Header byte: 0x80 | (timestamp_high << 1) | (timestamp_low >> 6)
    // Timestamp: 13 bits, 1ms units, wraps at 8192ms
    // Data bytes follow, each with MSB=0

    static constexpr size_t MAX_PACKET = 20; // BLE MTU

    // Encode MIDI messages to BLE packet
    // msgs: array of (status + data bytes), each message prefixed with length
    // Returns number of bytes written to output
    static size_t encode(uint32_t timestamp_ms, const uint8_t* msgs, size_t msg_count, uint8_t* output) {
        uint8_t ts = timestamp_ms & 0x1FFF;
        output[0] = 0x80 | ((ts >> 7) & 0x3F) | ((ts & 0x7F) << 1);
        size_t out_idx = 1;

        for (size_t i = 0; i < msg_count && out_idx < MAX_PACKET; ++i) {
            uint8_t len = msgs[0]; // First byte is length
            if (out_idx + len > MAX_PACKET) break;
            for (uint8_t j = 0; j < len && out_idx < MAX_PACKET; ++j) {
                output[out_idx++] = msgs[j + 1] & 0x7F; // Strip MSB
            }
            msgs += len + 1;
        }
        return out_idx;
    }

    // Decode BLE MIDI packet to MIDI messages
    // Returns number of messages decoded
    static size_t decode(const uint8_t* input, size_t len, uint8_t* output_msgs, size_t max_msgs) {
        if (len < 2) return 0;

        uint8_t header = input[0];
        if ((header & 0x80) == 0) return 0; // Invalid header

        uint32_t timestamp = ((header & 0x3F) << 7) | ((header >> 1) & 0x7F);
        // timestamp is 13-bit, we ignore upper bits for now

        size_t msg_count = 0;
        size_t in_idx = 1;
        uint8_t running_status = 0;

        while (in_idx < len && msg_count < max_msgs) {
            uint8_t byte = input[in_idx++];
            if (byte & 0x80) {
                // Status byte (MSB should be 0 in BLE MIDI, but handle anyway)
                running_status = byte;
                output_msgs[msg_count * 4] = 0; // placeholder for length
                output_msgs[msg_count * 4 + 1] = byte;
                size_t data_needed = get_data_bytes(byte);
                size_t data_written = 0;
                while (in_idx < len && data_written < data_needed) {
                    output_msgs[msg_count * 4 + 2 + data_written] = input[in_idx++] & 0x7F;
                    data_written++;
                }
                output_msgs[msg_count * 4] = data_written + 1; // length
                msg_count++;
            } else {
                // Data byte with running status
                if (running_status == 0) continue; // No running status
                output_msgs[msg_count * 4] = 0; // placeholder
                output_msgs[msg_count * 4 + 1] = running_status;
                output_msgs[msg_count * 4 + 2] = byte;
                size_t data_needed = get_data_bytes(running_status);
                size_t data_written = 1;
                while (in_idx < len && data_written < data_needed) {
                    output_msgs[msg_count * 4 + 2 + data_written] = input[in_idx++] & 0x7F;
                    data_written++;
                }
                output_msgs[msg_count * 4] = data_written + 1;
                msg_count++;
            }
        }
        return msg_count;
    }

private:
    static uint8_t get_data_bytes(uint8_t status) {
        uint8_t cmd = status & 0xF0;
        if (cmd == 0xC0 || cmd == 0xD0) return 1;
        if (cmd >= 0x80 && cmd <= 0xE0) return 2;
        return 0;
    }
};

} // namespace mdma