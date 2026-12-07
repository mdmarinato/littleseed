#pragma once

#include <cstdint>
#include <cstring>
#include <cctype>
#include <cmath>

namespace mdma {

// Bytebeat RPN (Reverse Polish Notation) VM
// Compiles expression to RPN once, then evaluates per sample

enum class BbTokenType : uint8_t {
    Invalid,
    Number,
    Variable,     // t, a, b, c, d
    UnaryOp,      // -, ~, !
    BinaryOp,     // * / % + - << >> < <= > >= == != & ^ | && ||
    TernaryQ,     // ?
    TernaryC,     // :
    ParenOpen,    // (
    ParenClose,   // )
    End
};

enum class BbOp : uint8_t {
    // Unary
    Neg, Not, BitNot,
    // Binary
    Mul, Div, Mod,
    Add, Sub,
    Shl, Shr,
    Lt, Le, Gt, Ge, Eq, Ne,
    BitAnd, BitXor, BitOr,
    LogAnd, LogOr,
    // Ternary
    Ternary
};

struct BbToken {
    BbTokenType type;
    union {
        int32_t number;
        uint8_t var_idx;      // 0=t, 1=a, 2=b, 3=c, 4=d
        BbOp op;
    };

    BbToken() : type(BbTokenType::Invalid), number(0) {}
    BbToken(BbTokenType t, int32_t n) : type(t), number(n) {}
    BbToken(BbTokenType t, uint8_t v) : type(t), var_idx(v) {}
    BbToken(BbTokenType t, BbOp o) : type(t), op(o) {}
    BbToken(BbTokenType t) : type(t), number(0) {}
};

class BytebeatCompiler {
public:
    BytebeatCompiler() : tokens_(), token_count_(0), error_pos_(0), error_msg_() {}

    // Compile expression string to RPN tokens
    // Returns true on success, false on error (check error_pos_ and error_msg_)
    bool compile(const char* expr) {
        token_count_ = 0;
        error_pos_ = 0;
        error_msg_.clear();

        const char* p = expr;
        BbToken output[BYTEBEAT_RPN_MAX_TOKENS];
        size_t output_count = 0;
        BbToken op_stack[BYTEBEAT_RPN_MAX_TOKENS];
        size_t op_stack_count = 0;

        auto precedence = [](BbOp op) -> int {
            switch (op) {
                case BbOp::Mul: case BbOp::Div: case BbOp::Mod: return 5;
                case BbOp::Add: case BbOp::Sub: return 4;
                case BbOp::Shl: case BbOp::Shr: return 3;
                case BbOp::Lt: case BbOp::Le: case BbOp::Gt: case BbOp::Ge:
                case BbOp::Eq: case BbOp::Ne: return 2;
                case BbOp::BitAnd: return 1;
                case BbOp::BitXor: return 0;
                case BbOp::BitOr: return -1;
                case BbOp::LogAnd: return -2;
                case BbOp::LogOr: return -3;
                default: return -4;
            }
        };

        auto is_right_assoc = [](BbOp op) -> bool {
            return op == BbOp::Ternary; // Only ternary is right-associative
        };

        while (*p && output_count < BYTEBEAT_RPN_MAX_TOKENS) {
            // Skip whitespace
            while (*p == ' ' || *p == '\t') p++;

            if (!*p) break;

            // Number literal
            if (isdigit(*p) || (*p == '0' && (p[1] == 'x' || p[1] == 'X'))) {
                int32_t val = 0;
                bool hex = false;
                if (*p == '0' && (p[1] == 'x' || p[1] == 'X')) {
                    hex = true;
                    p += 2;
                }
                while (*p) {
                    int digit = 0;
                    if (*p >= '0' && *p <= '9') digit = *p - '0';
                    else if (hex && *p >= 'a' && *p <= 'f') digit = *p - 'a' + 10;
                    else if (hex && *p >= 'A' && *p <= 'F') digit = *p - 'A' + 10;
                    else break;
                    val = val * (hex ? 16 : 10) + digit;
                    p++;
                }
                output[output_count++] = BbToken(BbTokenType::Number, val);
                continue;
            }

            // Variable (t, a, b, c, d)
            if (*p == 't' || *p == 'a' || *p == 'b' || *p == 'c' || *p == 'd') {
                uint8_t idx = (*p == 't') ? 0 : (*p - 'a' + 1);
                output[output_count++] = BbToken(BbTokenType::Variable, idx);
                p++;
                continue;
            }

            // Parentheses
            if (*p == '(') {
                op_stack[op_stack_count++] = BbToken(BbTokenType::ParenOpen);
                p++;
                continue;
            }
            if (*p == ')') {
                while (op_stack_count > 0 && op_stack[op_stack_count - 1].type != BbTokenType::ParenOpen) {
                    output[output_count++] = op_stack[--op_stack_count];
                }
                if (op_stack_count == 0) {
                    error_pos_ = p - expr;
                    error_msg_ = "Mismatched parentheses";
                    return false;
                }
                op_stack_count--; // Pop '('
                p++;
                continue;
            }

            // Ternary operators
            if (*p == '?') {
                op_stack[op_stack_count++] = BbToken(BbTokenType::TernaryQ);
                p++;
                continue;
            }
            if (*p == ':') {
                while (op_stack_count > 0 && op_stack[op_stack_count - 1].type != BbTokenType::TernaryQ) {
                    output[output_count++] = op_stack[--op_stack_count];
                }
                if (op_stack_count == 0) {
                    error_pos_ = p - expr;
                    error_msg_ = "Mismatched ternary operator";
                    return false;
                }
                op_stack_count--; // Pop '?'
                op_stack[op_stack_count++] = BbToken(BbTokenType::TernaryC);
                p++;
                continue;
            }

            // Operators (check multi-char first)
            BbOp op = BbOp::Mul; // default
            size_t op_len = 0;

#define CHECK_OP(str, opval, len) \
    if (strncmp(p, str, len) == 0) { op = opval; op_len = len; }

            CHECK_OP("<<", BbOp::Shl, 2)
            else CHECK_OP(">>", BbOp::Shr, 2)
            else CHECK_OP("<=", BbOp::Le, 2)
            else CHECK_OP(">=", BbOp::Ge, 2)
            else CHECK_OP("==", BbOp::Eq, 2)
            else CHECK_OP("!=", BbOp::Ne, 2)
            else CHECK_OP("&&", BbOp::LogAnd, 2)
            else CHECK_OP("||", BbOp::LogOr, 2)
            else if (*p == '*') { op = BbOp::Mul; op_len = 1; }
            else if (*p == '/') { op = BbOp::Div; op_len = 1; }
            else if (*p == '%') { op = BbOp::Mod; op_len = 1; }
            else if (*p == '+') { op = BbOp::Add; op_len = 1; }
            else if (*p == '-') { op = BbOp::Sub; op_len = 1; }
            else if (*p == '<') { op = BbOp::Lt; op_len = 1; }
            else if (*p == '>') { op = BbOp::Gt; op_len = 1; }
            else if (*p == '&') { op = BbOp::BitAnd; op_len = 1; }
            else if (*p == '^') { op = BbOp::BitXor; op_len = 1; }
            else if (*p == '|') { op = BbOp::BitOr; op_len = 1; }
            else if (*p == '~') { op = BbOp::BitNot; op_len = 1; }
            else if (*p == '!') { op = BbOp::Not; op_len = 1; }

            if (op_len > 0) {
                // Handle unary - and ~ and !
                bool is_unary = (op == BbOp::Sub || op == BbOp::BitNot || op == BbOp::Not) &&
                                (output_count == 0 || 
                                 (output_count > 0 && 
                                  (output[output_count-1].type == BbTokenType::ParenOpen ||
                                   output[output_count-1].type == BbTokenType::TernaryQ ||
                                   output[output_count-1].type == BbTokenType::TernaryC)));

                if (is_unary) {
                    if (op == BbOp::Sub) op = BbOp::Neg;
                    // Unary ops have highest precedence
                    while (op_stack_count > 0 && 
                           op_stack[op_stack_count - 1].type == BbTokenType::UnaryOp) {
                        output[output_count++] = op_stack[--op_stack_count];
                    }
                    op_stack[op_stack_count++] = BbToken(BbTokenType::UnaryOp, op);
                } else {
                    // Binary operator - pop higher or equal precedence
                    while (op_stack_count > 0) {
                        BbToken top = op_stack[op_stack_count - 1];
                        if (top.type == BbTokenType::BinaryOp) {
                            if (precedence(top.op) > precedence(op) ||
                                (precedence(top.op) == precedence(op) && !is_right_assoc(op))) {
                                output[output_count++] = op_stack[--op_stack_count];
                            } else break;
                        } else if (top.type == BbTokenType::UnaryOp) {
                            output[output_count++] = op_stack[--op_stack_count];
                        } else break;
                    }
                    op_stack[op_stack_count++] = BbToken(BbTokenType::BinaryOp, op);
                }
                p += op_len;
                continue;
            }

            // Unknown character
            error_pos_ = p - expr;
            error_msg_ = "Unknown character";
            return false;
        }

        // Pop remaining operators
        while (op_stack_count > 0) {
            BbToken top = op_stack[--op_stack_count];
            if (top.type == BbTokenType::ParenOpen) {
                error_pos_ = p - expr;
                error_msg_ = "Mismatched parentheses";
                return false;
            }
            output[output_count++] = top;
        }

        // Copy to member
        if (output_count > BYTEBEAT_RPN_MAX_TOKENS) output_count = BYTEBEAT_RPN_MAX_TOKENS;
        memcpy(tokens_, output, output_count * sizeof(BbToken));
        token_count_ = output_count;
        return true;
    }

    const BbToken* get_tokens() const { return tokens_; }
    size_t get_token_count() const { return token_count_; }
    size_t get_error_pos() const { return error_pos_; }
    const char* get_error_msg() const { return error_msg_.c_str(); }

private:
    static constexpr size_t BYTEBEAT_RPN_MAX_TOKENS = 128;
    BbToken tokens_[BYTEBEAT_RPN_MAX_TOKENS];
    size_t token_count_;
    size_t error_pos_;
    std::string error_msg_;
};

// Bytebeat VM - evaluates RPN tokens
class BytebeatVm {
public:
    BytebeatVm() : tokens_(nullptr), token_count_(0), t_(0), 
                   vars_{0,0,0,0,0}, sample_rate_(8000), phase_(0), phase_inc_(0) {}

    void set_tokens(const BbToken* tokens, size_t count) {
        tokens_ = tokens;
        token_count_ = count;
    }

    void set_sample_rate(uint32_t sr) { 
        sample_rate_ = sr; 
        phase_inc_ = (8000.0f / sr) * 65536.0f; // Q16.16
    }

    void set_variables(int32_t a, int32_t b, int32_t c, int32_t d) {
        vars_[1] = a & 255;
        vars_[2] = b & 255;
        vars_[3] = c & 255;
        vars_[4] = d & 255;
    }

    void reset() { t_ = 0; phase_ = 0; }

    // Evaluate one sample
    int32_t eval() {
        vars_[0] = t_ & 0xFFFFFFFF; // t is 32-bit
        int32_t stack[BYTEBEAT_STACK_SIZE];
        int sp = 0;

        for (size_t i = 0; i < token_count_; ++i) {
            const BbToken& tok = tokens_[i];
            switch (tok.type) {
                case BbTokenType::Number:
                    if (sp < BYTEBEAT_STACK_SIZE) stack[sp++] = tok.number;
                    break;
                case BbTokenType::Variable:
                    if (sp < BYTEBEAT_STACK_SIZE) stack[sp++] = vars_[tok.var_idx];
                    break;
                case BbTokenType::UnaryOp:
                    if (sp > 0) {
                        int32_t v = stack[--sp];
                        switch (tok.op) {
                            case BbOp::Neg: stack[sp++] = -v; break;
                            case BbOp::Not: stack[sp++] = !v; break;
                            case BbOp::BitNot: stack[sp++] = ~v; break;
                            default: break;
                        }
                    }
                    break;
                case BbTokenType::BinaryOp:
                    if (sp > 1) {
                        int32_t b = stack[--sp];
                        int32_t a = stack[--sp];
                        int32_t r = 0;
                        switch (tok.op) {
                            case BbOp::Mul: r = a * b; break;
                            case BbOp::Div: r = (b != 0) ? a / b : 0; break;
                            case BbOp::Mod: r = (b != 0) ? a % b : 0; break;
                            case BbOp::Add: r = a + b; break;
                            case BbOp::Sub: r = a - b; break;
                            case BbOp::Shl: r = a << (b & 31); break;
                            case BbOp::Shr: r = a >> (b & 31); break;
                            case BbOp::Lt: r = a < b; break;
                            case BbOp::Le: r = a <= b; break;
                            case BbOp::Gt: r = a > b; break;
                            case BbOp::Ge: r = a >= b; break;
                            case BbOp::Eq: r = a == b; break;
                            case BbOp::Ne: r = a != b; break;
                            case BbOp::BitAnd: r = a & b; break;
                            case BbOp::BitXor: r = a ^ b; break;
                            case BbOp::BitOr: r = a | b; break;
                            case BbOp::LogAnd: r = (a && b); break;
                            case BbOp::LogOr: r = (a || b); break;
                            default: break;
                        }
                        if (sp < BYTEBEAT_STACK_SIZE) stack[sp++] = r;
                    }
                    break;
                case BbTokenType::TernaryQ:
                    // Handled in TernaryC
                    break;
                case BbTokenType::TernaryC:
                    if (sp > 2) {
                        int32_t false_val = stack[--sp];
                        int32_t true_val = stack[--sp];
                        int32_t cond = stack[--sp];
                        stack[sp++] = cond ? true_val : false_val;
                    }
                    break;
                default:
                    break;
            }
        }

        int32_t result = (sp > 0) ? stack[sp - 1] : 0;
        t_++;
        return result;
    }

    // Process audio block at target sample rate (upsampling from 8kHz)
    void process_block(q16_16* output, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            // Upsample: eval at 8kHz rate
            while (phase_ >= 65536) {
                phase_ -= 65536;
                last_value_ = eval();
            }
            phase_ += phase_inc_;

            // Convert to audio: (value & 255) - 128, then scale to Q16.16
            int32_t v = (last_value_ & 255) - 128;
            output[i] = static_cast<q16_16>(v << 8); // -32768..32767
        }
    }

    // Get smoothed BB value for modulation (0..1)
    float get_mod_value() const {
        return (static_cast<float>(last_value_ & 255) - 128.0f) / 128.0f;
    }

    uint32_t get_t() const { return t_; }
    void set_t(uint32_t t) { t_ = t; }

private:
    static constexpr size_t BYTEBEAT_STACK_SIZE = 32;
    const BbToken* tokens_;
    size_t token_count_;
    uint32_t t_;
    int32_t vars_[5]; // t, a, b, c, d
    uint32_t sample_rate_;
    uint32_t phase_;
    uint32_t phase_inc_;
    int32_t last_value_ = 0;
};

} // namespace mdma