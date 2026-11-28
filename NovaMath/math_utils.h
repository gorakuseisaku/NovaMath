#pragma once
#include <array>
#include <cmath>
namespace MathUtils {
	inline constexpr auto CreateDoubleFactTable() {
		std::array<double, 171> table{};
		table.fill(1.0);
		for (int i = 1; i <= 170; ++i) {
			table[i] = table[i - 1] * static_cast<double>(i);
		}
		return table;
	}

	inline constexpr auto DOUBLE_FACT_TABLE = CreateDoubleFactTable();
	inline double FastFactDouble(int n) {
		if (n < 0) return NAN;
		if (n > 170) return INFINITY;
		return DOUBLE_FACT_TABLE[n];
	}
}