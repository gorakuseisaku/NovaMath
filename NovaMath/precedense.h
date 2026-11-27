#pragma once
#include <stdint.h>
enum class Precedense : int {
	PREC_NONE = 0,
	PREC_ASSIGN,
	PREC_EQUALITY,
	PREC_COMPARE,
	PREC_SUM,
	PREC_PRODUCT,
	PREC_UNARY,
	PREC_CALL
};
inline constexpr int operator+(Precedense prec) {
	return static_cast<int>(prec);
}