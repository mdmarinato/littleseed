#pragma once

#include <cstdint>
#include <cstring>
#include <algorithm>
#include <random>

namespace mdma {

enum class CaMode : uint8_t {
    Life,       // Conway's Game of Life (toroidal)
    Rule30,     // 1D elementary CA rule 30
    Rule90,     // 1D elementary CA rule 90
    Rule110,    // 1D elementary CA rule 110
    Euclid      // Euclidean rhythms per row
};

constexpr uint8_t CA_WIDTH = 16;
constexpr uint8_t CA_HEIGHT = 8;

struct CaParams {
    CaMode mode = CaMode::Life;
    float energy = 0.5f;        // 0..1 initial density / euclidean k/n
    float gate_prob = 0.8f;     // Probability of note on
    uint8_t octave_range = 2;   // 1..4 octaves
    uint8_t swing = 0;          // 0..50% swing
    uint8_t euclid_k = 4;       // Euclidean hits
    uint8_t euclid_n = 16;      // Euclidean steps
    uint8_t euclid_rot = 0;     // Rotation per row
    bool anti_stagnate = true;  // Inject noise if stuck
};

class CellularAutomaton {
public:
    CellularAutomaton() : grid_(), next_grid_(), params_(), gen_count_(0),
                          last_hash_(0), stagnate_count_(0), rng_state_(12345) {}

    void set_params(const CaParams& p) { params_ = p; reset(); }

    void set_mode(CaMode m) { params_.mode = m; reset(); }
    void set_energy(float e) { params_.energy = clamp_float(e, 0.0f, 1.0f); }
    void set_gate_prob(float p) { params_.gate_prob = clamp_float(p, 0.0f, 1.0f); }
    void set_octave_range(uint8_t r) { params_.octave_range = clamp_int(r, 1, 4); }
    void set_swing(uint8_t s) { params_.swing = clamp_int(s, 0, 50); }
    void set_euclid(uint8_t k, uint8_t n, uint8_t rot) {
        params_.euclid_k = k; params_.euclid_n = n; params_.euclid_rot = rot;
    }
    void set_anti_stagnate(bool v) { params_.anti_stagnate = v; }

    void reset() {
        std::fill_n(grid_, CA_WIDTH * CA_HEIGHT, 0);
        std::fill_n(next_grid_, CA_WIDTH * CA_HEIGHT, 0);
        gen_count_ = 0;
        last_hash_ = 0;
        stagnate_count_ = 0;
        randomize();
    }

    void randomize() {
        for (uint8_t y = 0; y < CA_HEIGHT; ++y) {
            for (uint8_t x = 0; x < CA_WIDTH; ++x) {
                float threshold = (params_.mode == CaMode::Euclid) ? 
                    static_cast<float>(params_.euclid_k) / params_.euclid_n : params_.energy;
                grid_[y * CA_WIDTH + x] = (rng_next() < threshold * 65536) ? 1 : 0;
            }
        }
    }

    void set_cell(uint8_t x, uint8_t y, uint8_t state) {
        if (x < CA_WIDTH && y < CA_HEIGHT) {
            grid_[y * CA_WIDTH + x] = state & 1;
        }
    }

    uint8_t get_cell(uint8_t x, uint8_t y) const {
        if (x < CA_WIDTH && y < CA_HEIGHT) return grid_[y * CA_WIDTH + x];
        return 0;
    }

    void toggle_cell(uint8_t x, uint8_t y) {
        if (x < CA_WIDTH && y < CA_HEIGHT) {
            grid_[y * CA_WIDTH + x] ^= 1;
        }
    }

    // Advance one generation
    void step() {
        switch (params_.mode) {
            case CaMode::Life: step_life(); break;
            case CaMode::Rule30: step_rule(30); break;
            case CaMode::Rule90: step_rule(90); break;
            case CaMode::Rule110: step_rule(110); break;
            case CaMode::Euclid: step_euclid(); break;
        }

        // Check for stagnation
        if (params_.anti_stagnate) {
            uint32_t hash = compute_hash();
            if (hash == last_hash_) {
                stagnate_count_++;
                if (stagnate_count_ > 16) {
                    inject_noise(0.1f);
                    stagnate_count_ = 0;
                }
            } else {
                stagnate_count_ = 0;
            }
            last_hash_ = hash;
        }

        gen_count_++;
        // Swap grids
        std::swap(grid_, next_grid_);
    }

    // Get active cells for current generation (for note generation)
    // Returns count of active cells, fills arrays with x,y positions
    size_t get_active_cells(uint8_t* out_x, uint8_t* out_y, size_t max_cells) const {
        size_t count = 0;
        for (uint8_t y = 0; y < CA_HEIGHT && count < max_cells; ++y) {
            for (uint8_t x = 0; x < CA_WIDTH && count < max_cells; ++x) {
                if (grid_[y * CA_WIDTH + x]) {
                    out_x[count] = x;
                    out_y[count] = y;
                    count++;
                }
            }
        }
        return count;
    }

    // Get gate probability for a cell
    float get_gate_prob(uint8_t x, uint8_t y) const {
        return params_.gate_prob;
    }

    // Get note for cell position (row = scale degree, col = time step)
    // This is handled by the sequencer using the scale
    uint8_t get_row(uint8_t y) const { return y; }
    uint8_t get_col(uint8_t x) const { return x; }

    uint32_t get_generation() const { return gen_count_; }

    // Copy grid for display
    void get_grid(uint8_t* out) const {
        memcpy(out, grid_, CA_WIDTH * CA_HEIGHT);
    }

private:
    uint8_t grid_[CA_WIDTH * CA_HEIGHT];
    uint8_t next_grid_[CA_WIDTH * CA_HEIGHT];
    CaParams params_;
    uint32_t gen_count_;
    uint32_t last_hash_;
    uint8_t stagnate_count_;

    // Simple LCG
    uint32_t rng_state_;
    uint32_t rng_next() {
        rng_state_ = rng_state_ * 1664525 + 1013904223;
        return rng_state_;
    }

    inline float clamp_float(float v, float min_v, float max_v) {
        return v < min_v ? min_v : (v > max_v ? max_v : v);
    }
    inline int clamp_int(int v, int min_v, int max_v) {
        return v < min_v ? min_v : (v > max_v ? max_v : v);
    }

    void step_life() {
        for (uint8_t y = 0; y < CA_HEIGHT; ++y) {
            for (uint8_t x = 0; x < CA_WIDTH; ++x) {
                int neighbors = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (dx == 0 && dy == 0) continue;
                        uint8_t nx = (x + dx + CA_WIDTH) % CA_WIDTH;
                        uint8_t ny = (y + dy + CA_HEIGHT) % CA_HEIGHT;
                        neighbors += grid_[ny * CA_WIDTH + nx];
                    }
                }
                uint8_t cell = grid_[y * CA_WIDTH + x];
                if (cell) {
                    next_grid_[y * CA_WIDTH + x] = (neighbors == 2 || neighbors == 3) ? 1 : 0;
                } else {
                    next_grid_[y * CA_WIDTH + x] = (neighbors == 3) ? 1 : 0;
                }
            }
        }
    }

    void step_rule(uint8_t rule) {
        // 1D CA: each row evolves independently
        // Rule encoded as 8 bits: 111, 110, 101, 100, 011, 010, 001, 000
        for (uint8_t y = 0; y < CA_HEIGHT; ++y) {
            for (uint8_t x = 0; x < CA_WIDTH; ++x) {
                uint8_t left = grid_[y * CA_WIDTH + (x + CA_WIDTH - 1) % CA_WIDTH];
                uint8_t center = grid_[y * CA_WIDTH + x];
                uint8_t right = grid_[y * CA_WIDTH + (x + 1) % CA_WIDTH];
                uint8_t pattern = (left << 2) | (center << 1) | right;
                next_grid_[y * CA_WIDTH + x] = (rule >> (7 - pattern)) & 1;
            }
        }
    }

    void step_euclid() {
        // Euclidean rhythm: each row is a Euclidean pattern
        // Pattern rotates each generation
        for (uint8_t y = 0; y < CA_HEIGHT; ++y) {
            uint8_t rot = (params_.euclid_rot * y + gen_count_) % params_.euclid_n;
            // Bjorklund algorithm for Euclidean rhythm
            for (uint8_t x = 0; x < CA_WIDTH; ++x) {
                uint8_t step = (x + rot) % params_.euclid_n;
                // Simple Euclidean: distribute k hits as evenly as possible in n steps
                next_grid_[y * CA_WIDTH + x] = (step * params_.euclid_k) % params_.euclid_n < params_.euclid_k ? 1 : 0;
            }
        }
    }

    void inject_noise(float amount) {
        for (size_t i = 0; i < CA_WIDTH * CA_HEIGHT; ++i) {
            if ((rng_next() & 0xFFFF) < amount * 65536) {
                grid_[i] ^= 1;
            }
        }
    }

    uint32_t compute_hash() const {
        uint32_t hash = 0;
        for (size_t i = 0; i < CA_WIDTH * CA_HEIGHT; ++i) {
            hash = hash * 31 + grid_[i];
        }
        return hash;
    }
};

} // namespace mdma