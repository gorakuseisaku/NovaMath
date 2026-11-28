#pragma once
#include <stdint.h>
enum class Precedense : int {
	PREC_NONE = 0,
	PREC_ASSIGN = 10,
	PREC_EQUALITY = 20,
	PREC_COMPARE = 30,
	PREC_SUM = 40,
	PREC_PRODUCT = 50,
	PREC_UNARY = 60,
	PREC_POW = 70,
	PREC_FACT = 80,
	PREC_CALL = 90
};
inline constexpr int operator+(Precedense prec) {
	return static_cast<int>(prec);
}