#pragma once
#include <stdint.h>
#include <span>
#include <vector>
#include "token.h"
enum class RpnOp : uint8_t {
    REG, CONST,
    ADD, SUB, MUL, DIV, POW, MOD, NEG,
    SIN, COS, TAN, EXP, LOG, SQRT
};

struct RpnItem {
    RpnOp op;
    uint16_t id = 0; 
    double val = 0.0; 
    bool operator==(const RpnItem&) const = default;
};