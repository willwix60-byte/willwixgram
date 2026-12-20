/*
This file is part of Willwixgram (fork of Telegram Desktop).
Pure C++20 math, curve, motion-blur, and validation helpers.
*/
#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace Willwix::Math {

struct MotionBlurResult {
	double blurX = 0.0;
	double blurY = 0.0;
};

struct RgbColor {
	uint8_t r = 12;
	uint8_t g = 19;
	uint8_t b = 34;
	bool valid = false;
};

[[nodiscard]] inline double Clamp(double value, double lo, double hi) {
	if (!std::isfinite(value)) {
		return lo;
	}
	return std::clamp(value, lo, hi);
}

[[nodiscard]] inline int ClampInt(int value, int lo, int hi) {
	return std::clamp(value, lo, hi);
}

[[nodiscard]] inline double SampleBezierAxis(double a1, double a2, double t) {
	const double inv = 1.0 - t;
	return 3.0 * inv * inv * t * a1
		+ 3.0 * inv * t * t * a2
		+ t * t * t;
}

[[nodiscard]] inline double SampleBezierDerivative(
		double a1,
		double a2,
		double t) {
	const double inv = 1.0 - t;
	return 3.0 * inv * inv * a1
		+ 6.0 * inv * t * (a2 - a1)
		+ 3.0 * t * t * (1.0 - a2);
}

[[nodiscard]] inline double EvaluateCubicBezier(
		double x1,
		double y1,
		double x2,
		double y2,
		double progress) {
	const double x = Clamp(progress, 0.0, 1.0);
	if (x <= 0.0) {
		return 0.0;
	}
	if (x >= 1.0) {
		return 1.0;
	}
	const double cx1 = Clamp(x1, 0.0, 1.0);
	const double cx2 = Clamp(x2, 0.0, 1.0);

	// Newton-Raphson with bisection fallback for guaranteed convergence.
	double t = x;
	for (int i = 0; i < 6; ++i) {
		const double err = SampleBezierAxis(cx1, cx2, t) - x;
		if (std::abs(err) < 1e-6) {
			break;
		}
		const double deriv = SampleBezierDerivative(cx1, cx2, t);
		if (std::abs(deriv) < 1e-6) {
			break;
		}
		t = Clamp(t - err / deriv, 0.0, 1.0);
	}
	if (std::abs(SampleBezierAxis(cx1, cx2, t) - x) > 1e-5) {
		double lo = 0.0;
		double hi = 1.0;
		t = x;
		for (int i = 0; i < 16; ++i) {
			const double mid = 0.5 * (lo + hi);
			const double val = SampleBezierAxis(cx1, cx2, mid);
			if (val < x) {
				lo = mid;
			} else {
				hi = mid;
			}
			t = mid;
		}
	}
	return SampleBezierAxis(y1, y2, t);
}

[[nodiscard]] inline MotionBlurResult ComputeMotionBlur(
		double dx,
		double dy,
		double dtMs,
		int intensityPercent,
		int thresholdPx,
		int maxRadiusPx,
		bool directional) {
	const double dt = Clamp(dtMs, 4.0, 100.0);
	const double norm = 16.6667 / dt;
	const double vx = std::abs(dx) * norm;
	const double vy = std::abs(dy) * norm;
	const double speed = std::hypot(vx, vy);
	const double threshold = static_cast<double>(ClampInt(thresholdPx, 2, 64));
	const int intensity = ClampInt(intensityPercent, 0, 100);
	const double maxRadius = static_cast<double>(ClampInt(maxRadiusPx, 1, 24));

	if (intensity <= 0 || speed <= threshold) {
		return {};
	}

	const double gain = (static_cast<double>(intensity) / 100.0) * 0.22;
	if (directional) {
		const double bx = std::min(
			maxRadius,
			std::max(0.0, vx - threshold * 0.6) * gain);
		const double by = std::min(
			maxRadius,
			std::max(0.0, vy - threshold * 0.6) * gain);
		return { bx, by };
	}
	const double iso = std::min(maxRadius, (speed - threshold) * gain * 0.75);
	return { iso, iso };
}

[[nodiscard]] inline bool IsValidPluginId(std::string_view id) {
	if (id.size() < 2 || id.size() > 64) {
		return false;
	}
	const auto first = static_cast<unsigned char>(id.front());
	if (!std::isalnum(first)) {
		return false;
	}
	for (const char ch : id) {
		const auto c = static_cast<unsigned char>(ch);
		if (!(std::isalnum(c) || ch == '-' || ch == '_')) {
			return false;
		}
	}
	return true;
}

[[nodiscard]] inline bool IsValidSha256Hex(std::string_view hex) {
	if (hex.size() != 64) {
		return false;
	}
	for (const char ch : hex) {
		const auto c = static_cast<unsigned char>(ch);
		if (!std::isxdigit(c)) {
			return false;
		}
	}
	return true;
}

[[nodiscard]] inline int CompareSemver(std::string_view a, std::string_view b) {
	const auto parse = [](std::string_view v) {
		std::array<int, 3> out = { 0, 0, 0 };
		if (!v.empty() && (v.front() == 'v' || v.front() == 'V')) {
			v.remove_prefix(1);
		}
		size_t part = 0;
		size_t pos = 0;
		while (part < 3 && pos < v.size()) {
			int value = 0;
			while (pos < v.size()
				&& std::isdigit(static_cast<unsigned char>(v[pos]))) {
				value = value * 10 + (v[pos] - '0');
				++pos;
			}
			out[part++] = value;
			while (pos < v.size() && v[pos] != '.') {
				++pos;
			}
			if (pos < v.size() && v[pos] == '.') {
				++pos;
			}
		}
		return out;
	};
	const auto pa = parse(a);
	const auto pb = parse(b);
	for (size_t i = 0; i < 3; ++i) {
		if (pa[i] != pb[i]) {
			return (pa[i] > pb[i]) ? 1 : -1;
		}
	}
	return 0;
}

[[nodiscard]] inline RgbColor ParseHexColor(std::string_view hex) {
	if (hex.size() != 7 || hex[0] != '#') {
		return {};
	}
	const auto nibble = [](char ch) -> int {
		if (ch >= '0' && ch <= '9') return ch - '0';
		if (ch >= 'a' && ch <= 'f') return 10 + (ch - 'a');
		if (ch >= 'A' && ch <= 'F') return 10 + (ch - 'A');
		return -1;
	};
	int vals[6] = {};
	for (int i = 0; i < 6; ++i) {
		vals[i] = nibble(hex[static_cast<size_t>(i + 1)]);
		if (vals[i] < 0) {
			return {};
		}
	}
	return {
		static_cast<uint8_t>((vals[0] << 4) | vals[1]),
		static_cast<uint8_t>((vals[2] << 4) | vals[3]),
		static_cast<uint8_t>((vals[4] << 4) | vals[5]),
		true,
	};
}

} // namespace Willwix::Math
