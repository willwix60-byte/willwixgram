/*
This file is part of Willwixgram (fork of Telegram Desktop).
*/
#include "willwix/willwix_fx.h"

#include "willwix/willwix_math.h"
#include "willwix/willwix_settings.h"
#include "ui/effects/animation_value.h"

#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QHash>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtGui/QCursor>
#include <QtGui/QImage>
#include <QtGui/QLinearGradient>
#include <QtGui/QMovie>
#include <QtGui/QRadialGradient>

#include <array>
#include <cmath>
#include <memory>

namespace Willwix::Fx {
namespace {

struct OriginalTransitions {
	bool captured = false;
	anim::transition linear;
	anim::transition sineInOut;
	anim::transition halfSine;
	anim::transition easeOutBack;
	anim::transition easeInCirc;
	anim::transition easeOutCirc;
	anim::transition easeInCubic;
	anim::transition easeOutCubic;
	anim::transition easeInQuint;
	anim::transition easeOutQuint;
};

OriginalTransitions &Originals() {
	static OriginalTransitions orig;
	return orig;
}

[[nodiscard]] std::array<double, 4> ActiveBezierForConfig(const SettingsData &cfg) {
	switch (cfg.easingPreset) {
	case EasingPreset::AppleSpring: return { 0.22, 1.00, 0.36, 1.00 };
	case EasingPreset::FluidSilk: return { 0.16, 1.00, 0.30, 1.00 };
	case EasingPreset::SnappyPro: return { 0.20, 0.90, 0.20, 1.00 };
	case EasingPreset::Bouncy: return { 0.34, 1.48, 0.64, 1.00 };
	case EasingPreset::Linear: return { 0.00, 0.00, 1.00, 1.00 };
	case EasingPreset::CustomBezier:
		return {
			cfg.customBezierX1,
			cfg.customBezierY1,
			cfg.customBezierX2,
			cfg.customBezierY2,
		};
	case EasingPreset::Default:
		break;
	}
	return { 0.22, 1.00, 0.36, 1.00 };
}

[[nodiscard]] anim::transition MakeWrappedTransition(
		const anim::transition &fallback,
		bool useCustomBezier,
		std::array<double, 4> bezier,
		double speedFactor) {
	return [=](const float64 &delta, const float64 &dt) -> float64 {
		const double scaledDt = Math::Clamp(dt * speedFactor, 0.0, 1.0);
		if (!useCustomBezier) {
			return fallback(delta, scaledDt);
		}
		const double eased = Math::EvaluateCubicBezier(
			bezier[0],
			bezier[1],
			bezier[2],
			bezier[3],
			scaledDt);
		return delta * eased;
	};
}

[[nodiscard]] QColor ParseQColor(const QString &hex, QColor fallback) {
	const auto rgb = Math::ParseHexColor(hex.toStdString());
	return rgb.valid ? QColor(rgb.r, rgb.g, rgb.b) : fallback;
}

// Fast 3x3 box blur helper for low-res shader/wallpaper images.
void SoftBlurImage(QImage &img, int passes) {
	if (passes <= 0 || img.width() < 4 || img.height() < 4) {
		return;
	}
	const int clampedPasses = Math::ClampInt(passes, 1, 6);
	QImage tmp(img.size(), QImage::Format_RGB32);
	const int w = img.width();
	const int h = img.height();

	for (int pass = 0; pass < clampedPasses; ++pass) {
		for (int y = 0; y < h; ++y) {
			const auto *src = reinterpret_cast<const QRgb*>(img.constScanLine(y));
			auto *dst = reinterpret_cast<QRgb*>(tmp.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const int xm = std::max(0, x - 1);
				const int xp = std::min(w - 1, x + 1);
				const QRgb c0 = src[xm];
				const QRgb c1 = src[x];
				const QRgb c2 = src[xp];
				const int r = (qRed(c0) + qRed(c1) * 2 + qRed(c2)) >> 2;
				const int g = (qGreen(c0) + qGreen(c1) * 2 + qGreen(c2)) >> 2;
				const int b = (qBlue(c0) + qBlue(c1) * 2 + qBlue(c2)) >> 2;
				dst[x] = qRgb(r, g, b);
			}
		}
		for (int y = 0; y < h; ++y) {
			const int ym = std::max(0, y - 1);
			const int yp = std::min(h - 1, y + 1);
			const auto *s0 = reinterpret_cast<const QRgb*>(tmp.constScanLine(ym));
			const auto *s1 = reinterpret_cast<const QRgb*>(tmp.constScanLine(y));
			const auto *s2 = reinterpret_cast<const QRgb*>(tmp.constScanLine(yp));
			auto *dst = reinterpret_cast<QRgb*>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const int r = (qRed(s0[x]) + qRed(s1[x]) * 2 + qRed(s2[x])) >> 2;
				const int g = (qGreen(s0[x]) + qGreen(s1[x]) * 2 + qGreen(s2[x])) >> 2;
				const int b = (qBlue(s0[x]) + qBlue(s1[x]) * 2 + qBlue(s2[x])) >> 2;
				dst[x] = qRgb(r, g, b);
			}
		}
	}
}

class WallpaperRuntime final {
public:
	static WallpaperRuntime &Instance() {
		static WallpaperRuntime inst;
		return inst;
	}

	WallpaperRuntime() {
		_clock.start();
		_ticker.setSingleShot(false);
		QObject::connect(&_ticker, &QTimer::timeout, [this] {
			onTick();
		});
	}

	void invalidateMedia() {
		_loadedPath.clear();
		_staticImage = QImage();
		if (_movie) {
			_movie->stop();
			_movie.reset();
		}
		_lastShaderFrameMs = -1;
	}

	bool paint(
			QPainter &p,
			QSize fill,
			QRect clip,
			QWidget *widget,
			bool paused) {
		const auto &cfg = Settings::Instance().data();
		if (!cfg.liveWallpaperEnabled || fill.width() <= 0 || fill.height() <= 0) {
			return false;
		}

		if (widget) {
			registerTarget(widget);
			ensureTicker(cfg, paused);
		}

		const double brightness = double(Math::ClampInt(cfg.wallpaperBrightness, 20, 150)) / 100.0;
		const auto targetRect = QRect(QPoint(0, 0), fill);

		QPointF parallaxOffset(0.0, 0.0);
		if (cfg.wallpaperParallax && widget && widget->isVisible()) {
			const auto globalPos = QCursor::pos();
			const auto localPos = widget->mapFromGlobal(globalPos);
			const double nx = Math::Clamp(
				(double(localPos.x()) / std::max(1, fill.width())) - 0.5,
				-0.5,
				0.5);
			const double ny = Math::Clamp(
				(double(localPos.y()) / std::max(1, fill.height())) - 0.5,
				-0.5,
				0.5);
			parallaxOffset = QPointF(-nx * 24.0, -ny * 18.0);
		}

		p.save();
		p.setClipRect(clip);
		p.setRenderHint(QPainter::SmoothPixmapTransform, true);

		bool drewFrame = false;
		if (cfg.wallpaperMode == WallpaperMode::File && !cfg.customWallpaperPath.isEmpty()) {
			ensureMediaLoaded(cfg.customWallpaperPath, cfg.wallpaperSpeed);
			QImage frame;
			if (_movie && _movie->isValid()) {
				if (paused && _movie->state() == QMovie::Running) {
					_movie->setPaused(true);
				} else if (!paused && _movie->state() != QMovie::Running) {
					_movie->setPaused(false);
					if (_movie->state() == QMovie::NotRunning) {
						_movie->start();
					}
				}
				frame = _movie->currentImage();
			} else if (!_staticImage.isNull()) {
				frame = _staticImage;
			}
			if (!frame.isNull()) {
				drawScaledImage(p, frame, targetRect, parallaxOffset, cfg.wallpaperBlur);
				drewFrame = true;
			}
		}

		if (!drewFrame) {
			updateShaderFrame(cfg, paused);
			drawScaledImage(p, _shaderBuffer, targetRect, parallaxOffset, cfg.wallpaperBlur);
		}

		// Brightness adjustment overlay.
		if (brightness < 0.99) {
			const int alpha = Math::ClampInt(int((1.0 - brightness) * 230.0), 0, 225);
			p.fillRect(clip, QColor(0, 0, 0, alpha));
		} else if (brightness > 1.01) {
			const int alpha = Math::ClampInt(int((brightness - 1.0) * 110.0), 0, 90);
			p.fillRect(clip, QColor(255, 255, 255, alpha));
		}

		if (cfg.liquidGlassEnabled) {
			PaintLiquidGlassOverlay(p, targetRect, false);
		}

		p.restore();
		return true;
	}

private:
	void registerTarget(QWidget *widget) {
		for (const auto &w : _targets) {
			if (w.data() == widget) {
				return;
			}
		}
		_targets.push_back(QPointer<QWidget>(widget));
	}

	void ensureTicker(const SettingsData &cfg, bool paused) {
		const int fps = Math::ClampInt(cfg.wallpaperFps, 15, 60);
		const int intervalMs = std::max(16, 1000 / fps);
		if (paused) {
			if (_ticker.isActive()) {
				_ticker.stop();
			}
			return;
		}
		if (!_ticker.isActive() || _ticker.interval() != intervalMs) {
			_ticker.start(intervalMs);
		}
	}

	void onTick() {
		const auto &cfg = Settings::Instance().data();
		if (!cfg.liveWallpaperEnabled) {
			_ticker.stop();
			return;
		}
		bool anyVisible = false;
		for (auto it = _targets.begin(); it != _targets.end();) {
			if (it->isNull()) {
				it = _targets.erase(it);
				continue;
			}
			if ((*it)->isVisible()) {
				anyVisible = true;
				(*it)->update();
			}
			++it;
		}
		if (!anyVisible) {
			_ticker.stop();
		}
	}

	void ensureMediaLoaded(const QString &path, int speedPercent) {
		if (_loadedPath == path) {
			if (_movie) {
				_movie->setSpeed(Math::ClampInt(speedPercent, 10, 250));
			}
			return;
		}
		invalidateMedia();
		_loadedPath = path;
		QFileInfo info(path);
		if (!info.exists() || !info.isFile()) {
			return;
		}
		const auto ext = info.suffix().toLower();
		if (ext == QStringLiteral("gif") || ext == QStringLiteral("webp")) {
			auto movie = std::make_unique<QMovie>(path);
			if (movie->isValid()) {
				movie->setCacheMode(QMovie::CacheAll);
				movie->setSpeed(Math::ClampInt(speedPercent, 10, 250));
				movie->start();
				_movie = std::move(movie);
				return;
			}
		}
		QImage img(path);
		if (!img.isNull()) {
			_staticImage = img.convertToFormat(QImage::Format_RGB32);
		}
	}

	void drawScaledImage(
			QPainter &p,
			const QImage &src,
			QRect targetRect,
			QPointF parallax,
			int blurPx) {
		if (src.isNull()) {
			return;
		}
		const int pad = (parallax.isNull() ? 0 : 28);
		const QRect drawRect = targetRect.adjusted(-pad, -pad, pad, pad).translated(
			int(std::round(parallax.x())),
			int(std::round(parallax.y())));
		if (blurPx > 0 && src.width() <= 240) {
			QImage blurred = src.copy();
			SoftBlurImage(blurred, std::max(1, blurPx / 4));
			p.drawImage(drawRect, blurred);
		} else {
			p.drawImage(drawRect, src);
		}
	}

	void updateShaderFrame(const SettingsData &cfg, bool paused) {
		const qint64 nowMs = _clock.elapsed();
		const int minStep = std::max(16, 1000 / Math::ClampInt(cfg.wallpaperFps, 15, 60));
		if (!_shaderBuffer.isNull() && (paused || (nowMs - _lastShaderFrameMs) < minStep)) {
			return;
		}
		_lastShaderFrameMs = nowMs;

		constexpr int kW = 144;
		constexpr int kH = 90;
		if (_shaderBuffer.size() != QSize(kW, kH)) {
			_shaderBuffer = QImage(kW, kH, QImage::Format_RGB32);
		}

		const double t = (double(nowMs) * 0.001)
			* (double(Math::ClampInt(cfg.wallpaperSpeed, 10, 250)) / 100.0);
		const auto accent = ParseQColor(cfg.glassAccentHex, QColor(86, 194, 255));
		const double ar = accent.redF();
		const double ag = accent.greenF();
		const double ab = accent.blueF();

		for (int y = 0; y < kH; ++y) {
			const double v = double(y) / double(kH - 1);
			auto *line = reinterpret_cast<QRgb*>(_shaderBuffer.scanLine(y));
			for (int x = 0; x < kW; ++x) {
				const double u = double(x) / double(kW - 1);
				double r = 0.04;
				double g = 0.06;
				double b = 0.12;

				switch (cfg.shaderPreset) {
				case ShaderPreset::AuroraLiquid: {
					const double w1 = std::sin(u * 4.2 + t * 0.75 + std::sin(v * 3.1 - t * 0.45));
					const double w2 = std::cos(v * 5.0 - t * 0.60 + std::sin(u * 2.8 + t * 0.35));
					const double ribbon = std::exp(-std::pow((v - 0.45 - 0.16 * w1) * 3.4, 2.0));
					const double glow = 0.5 + 0.5 * w2;
					r = 0.04 + ribbon * (0.14 + 0.40 * ar) + glow * 0.06;
					g = 0.07 + ribbon * (0.42 + 0.38 * ag) + glow * 0.12;
					b = 0.14 + ribbon * (0.48 + 0.35 * ab) + (1.0 - v) * 0.16;
					break;
				}
				case ShaderPreset::ObsidianPlasma: {
					const double f = std::sin(u * 6.0 + t * 0.9)
						+ std::sin(v * 5.2 - t * 0.7)
						+ std::sin((u + v) * 4.5 + t * 0.55);
					const double wave = 0.5 + 0.5 * std::sin(f * 1.15);
					r = 0.04 + wave * (0.18 + 0.35 * ar);
					g = 0.04 + wave * (0.10 + 0.28 * ag);
					b = 0.08 + wave * (0.30 + 0.42 * ab);
					break;
				}
				case ShaderPreset::CyberNebula: {
					const double dx = u - 0.5 + 0.18 * std::sin(t * 0.45);
					const double dy = v - 0.5 + 0.14 * std::cos(t * 0.38);
					const double dist = std::hypot(dx, dy);
					const double swirl = std::sin(dist * 9.0 - t * 1.1 + std::atan2(dy, dx) * 2.0);
					const double core = std::exp(-dist * 2.8);
					r = 0.06 + core * 0.42 + std::max(0.0, swirl) * 0.26 * ar;
					g = 0.03 + core * 0.16 + std::max(0.0, -swirl) * 0.24 * ag;
					b = 0.14 + core * 0.52 + (0.5 + 0.5 * swirl) * 0.28;
					break;
				}
				case ShaderPreset::LiquidPrism: {
					const double phase = u * 3.8 + v * 2.6 + std::sin(u * 4.5 - t * 0.8) * 0.7;
					const double caR = 0.5 + 0.5 * std::sin(phase + t * 0.9);
					const double caG = 0.5 + 0.5 * std::sin(phase + t * 0.9 + 1.1);
					const double caB = 0.5 + 0.5 * std::sin(phase + t * 0.9 + 2.2);
					const double sheen = std::pow(0.5 + 0.5 * std::cos((u - v) * 5.0 + t * 0.7), 3.0);
					r = 0.07 + caR * 0.26 + sheen * 0.22;
					g = 0.09 + caG * 0.30 + sheen * 0.24;
					b = 0.16 + caB * 0.42 + sheen * 0.28;
					break;
				}
				case ShaderPreset::MatrixHorizon: {
					const double horizon = 0.34;
					if (v < horizon) {
						const double sky = v / horizon;
						r = 0.02 + sky * 0.06;
						g = 0.05 + sky * 0.10;
						b = 0.10 + sky * 0.22;
					} else {
						const double depth = (v - horizon) / (1.0 - horizon);
						const double z = 1.0 / (depth + 0.08);
						const double gx = std::abs(std::sin((u - 0.5) * z * 4.5));
						const double gz = std::abs(std::sin(z * 2.2 - t * 2.6));
						const double grid = ((gx > 0.94 || gz > 0.94) ? 1.0 : 0.0) * depth;
						r = 0.03 + grid * (0.18 + 0.55 * ar);
						g = 0.05 + grid * (0.45 + 0.45 * ag);
						b = 0.10 + grid * (0.55 + 0.35 * ab);
					}
					break;
				}
				}

				const int ir = Math::ClampInt(int(r * 255.0), 0, 255);
				const int ig = Math::ClampInt(int(g * 255.0), 0, 255);
				const int ib = Math::ClampInt(int(b * 255.0), 0, 255);
				line[x] = qRgb(ir, ig, ib);
			}
		}
	}

	QElapsedTimer _clock;
	QTimer _ticker;
	QImage _shaderBuffer;
	qint64 _lastShaderFrameMs = -1;
	QString _loadedPath;
	QImage _staticImage;
	std::unique_ptr<QMovie> _movie;
	std::vector<QPointer<QWidget>> _targets;
};

struct ScrollBlurState {
	double blurY = 0.0;
	double signedVelocity = 0.0;
	qint64 lastScrollMs = 0;
	bool decayScheduled = false;
};

QHash<const QWidget*, ScrollBlurState> &BlurStates() {
	static QHash<const QWidget*, ScrollBlurState> states;
	return states;
}

QElapsedTimer &MotionClock() {
	static QElapsedTimer timer = [] {
		QElapsedTimer t;
		t.start();
		return t;
	}();
	return timer;
}

} // namespace

void Initialize() {
	auto &orig = Originals();
	if (!orig.captured) {
		orig.captured = true;
		orig.linear = anim::linear;
		orig.sineInOut = anim::sineInOut;
		orig.halfSine = anim::halfSine;
		orig.easeOutBack = anim::easeOutBack;
		orig.easeInCirc = anim::easeInCirc;
		orig.easeOutCirc = anim::easeOutCirc;
		orig.easeInCubic = anim::easeInCubic;
		orig.easeOutCubic = anim::easeOutCubic;
		orig.easeInQuint = anim::easeInQuint;
		orig.easeOutQuint = anim::easeOutQuint;
	}

	static rpl::lifetime Lifetime;
	Settings::Instance().animationsChanges() | rpl::on_next([] {
		ApplyAnimationSettings();
	}, Lifetime);
	Settings::Instance().wallpaperChanges() | rpl::on_next([] {
		WallpaperRuntime::Instance().invalidateMedia();
	}, Lifetime);

	ApplyAnimationSettings();
}

void ApplyAnimationSettings() {
	const auto &orig = Originals();
	if (!orig.captured) {
		return;
	}
	const auto &cfg = Settings::Instance().data();
	anim::SetDisabled(cfg.disableAllAnimations);
	anim::SetSlowMultiplier(Math::ClampInt(cfg.animationSlowMultiplier, 1, 5));

	if (!cfg.animationsCustomEnabled
		|| (cfg.easingPreset == EasingPreset::Default && cfg.animationSpeedPercent == 100)) {
		anim::linear = orig.linear;
		anim::sineInOut = orig.sineInOut;
		anim::halfSine = orig.halfSine;
		anim::easeOutBack = orig.easeOutBack;
		anim::easeInCirc = orig.easeInCirc;
		anim::easeOutCirc = orig.easeOutCirc;
		anim::easeInCubic = orig.easeInCubic;
		anim::easeOutCubic = orig.easeOutCubic;
		anim::easeInQuint = orig.easeInQuint;
		anim::easeOutQuint = orig.easeOutQuint;
		return;
	}

	const double speedFactor = double(Math::ClampInt(cfg.animationSpeedPercent, 25, 250)) / 100.0;
	const bool useCustom = (cfg.easingPreset != EasingPreset::Default);
	const auto bezier = ActiveBezierForConfig(cfg);

	anim::linear = MakeWrappedTransition(orig.linear, false, bezier, speedFactor);
	anim::sineInOut = MakeWrappedTransition(orig.sineInOut, useCustom, bezier, speedFactor);
	anim::halfSine = MakeWrappedTransition(orig.halfSine, useCustom, bezier, speedFactor);
	anim::easeOutBack = MakeWrappedTransition(orig.easeOutBack, useCustom, bezier, speedFactor);
	anim::easeInCirc = MakeWrappedTransition(orig.easeInCirc, useCustom, bezier, speedFactor);
	anim::easeOutCirc = MakeWrappedTransition(orig.easeOutCirc, useCustom, bezier, speedFactor);
	anim::easeInCubic = MakeWrappedTransition(orig.easeInCubic, useCustom, bezier, speedFactor);
	anim::easeOutCubic = MakeWrappedTransition(orig.easeOutCubic, useCustom, bezier, speedFactor);
	anim::easeInQuint = MakeWrappedTransition(orig.easeInQuint, useCustom, bezier, speedFactor);
	anim::easeOutQuint = MakeWrappedTransition(orig.easeOutQuint, useCustom, bezier, speedFactor);
}

bool PaintChatBackground(
		QPainter &p,
		QSize fill,
		QRect clip,
		QWidget *widget,
		bool paused) {
	return WallpaperRuntime::Instance().paint(p, fill, clip, widget, paused);
}

void PaintLiquidGlassOverlay(QPainter &p, QRect rect, bool strong) {
	const auto &cfg = Settings::Instance().data();
	if (!cfg.liquidGlassEnabled || rect.isEmpty()) {
		return;
	}

	const auto tint = ParseQColor(cfg.glassTintHex, QColor(12, 19, 34));
	const auto accent = ParseQColor(cfg.glassAccentHex, QColor(86, 194, 255));
	const double opacityScale = double(Math::ClampInt(cfg.glassOpacity, 10, 95)) / 100.0;
	const double specular = double(Math::ClampInt(cfg.glassSpecular, 0, 100)) / 100.0;
	const double refraction = double(Math::ClampInt(cfg.glassRefraction, 0, 100)) / 100.0;

	p.save();
	p.setRenderHint(QPainter::Antialiasing, true);

	// 1. Translucent frosted glass tint veil.
	QColor veil = tint;
	veil.setAlpha(Math::ClampInt(int((strong ? 160.0 : 88.0) * opacityScale), 12, 180));
	p.fillRect(rect, veil);

	// 2. Specular top-left Liquid Glass refraction sheen.
	if (specular > 0.02) {
		QLinearGradient sheen(rect.topLeft(), rect.bottomRight());
		QColor topSpec(255, 255, 255, Math::ClampInt(int(specular * (strong ? 52.0 : 28.0)), 0, 80));
		QColor midAccent = accent;
		midAccent.setAlpha(Math::ClampInt(int(refraction * (strong ? 34.0 : 18.0)), 0, 60));
		QColor bottomSpec(255, 255, 255, Math::ClampInt(int(specular * (strong ? 22.0 : 10.0)), 0, 40));
		sheen.setColorAt(0.0, topSpec);
		sheen.setColorAt(0.35, midAccent);
		sheen.setColorAt(0.75, QColor(0, 0, 0, 0));
		sheen.setColorAt(1.0, bottomSpec);
		p.fillRect(rect, sheen);
	}

	// 3. Subtle chromatic edge prism highlight along top edge.
	if (cfg.glassChromaticEdge && specular > 0.1) {
		QLinearGradient edge(rect.topLeft(), rect.topRight());
		const int alpha = Math::ClampInt(int(specular * 70.0), 10, 90);
		edge.setColorAt(0.0, QColor(86, 194, 255, alpha));
		edge.setColorAt(0.5, QColor(255, 255, 255, alpha));
		edge.setColorAt(1.0, QColor(244, 63, 151, alpha));
		p.fillRect(QRect(rect.left(), rect.top(), rect.width(), 2), edge);
	}

	p.restore();
}

void RecordListScroll(QWidget *widget, int deltaY) {
	if (!widget || deltaY == 0) {
		return;
	}
	const auto &cfg = Settings::Instance().data();
	if (!cfg.motionBlurEnabled || !cfg.motionBlurScroll) {
		return;
	}

	const qint64 now = MotionClock().elapsed();
	auto &state = BlurStates()[widget];
	const double dtMs = (state.lastScrollMs > 0)
		? double(std::max<qint64>(4, now - state.lastScrollMs))
		: 16.667;
	state.lastScrollMs = now;

	const auto mb = Math::ComputeMotionBlur(
		0.0,
		double(deltaY),
		dtMs,
		cfg.motionBlurIntensity,
		cfg.motionBlurThreshold,
		cfg.motionBlurMaxRadius,
		cfg.motionBlurDirectional);

	state.blurY = std::max(state.blurY * 0.65, mb.blurY);
	state.signedVelocity = (deltaY > 0) ? state.blurY : -state.blurY;

	if (state.blurY > 0.4 && !state.decayScheduled) {
		state.decayScheduled = true;
		QPointer<QWidget> weak(widget);
		QTimer::singleShot(16, [weak] {
			if (!weak) {
				return;
			}
			auto &states = BlurStates();
			auto it = states.find(weak.data());
			if (it == states.end()) {
				return;
			}
			it->decayScheduled = false;
			const qint64 elapsed = MotionClock().elapsed() - it->lastScrollMs;
			if (elapsed > 24) {
				it->blurY *= 0.62;
				it->signedVelocity *= 0.62;
			}
			if (it->blurY < 0.35) {
				it->blurY = 0.0;
				it->signedVelocity = 0.0;
			}
			weak->update();
		});
	}
}

void PaintListMotionBlur(QPainter &p, QWidget *widget, QRect clip) {
	if (!widget || clip.isEmpty()) {
		return;
	}
	const auto &cfg = Settings::Instance().data();
	if (!cfg.motionBlurEnabled || !cfg.motionBlurScroll) {
		return;
	}
	auto &states = BlurStates();
	auto it = states.find(widget);
	if (it == states.end() || it->blurY < 0.45) {
		return;
	}

	const double strength = Math::Clamp(
		it->blurY / double(std::max(2, cfg.motionBlurMaxRadius)),
		0.0,
		1.0);
	const auto accent = ParseQColor(cfg.glassAccentHex, QColor(86, 194, 255));
	const int bandHeight = Math::ClampInt(int(36.0 + strength * 96.0), 24, clip.height() / 2);

	p.save();
	p.setClipRect(clip);

	// Directional edge motion-streak blur veil (top & bottom viewport trails).
	QLinearGradient topGrad(
		QPointF(clip.left(), clip.top()),
		QPointF(clip.left(), clip.top() + bandHeight));
	QColor edgeTint = accent;
	edgeTint.setAlpha(Math::ClampInt(int(strength * (it->signedVelocity > 0 ? 58.0 : 32.0)), 0, 72));
	topGrad.setColorAt(0.0, edgeTint);
	topGrad.setColorAt(1.0, QColor(0, 0, 0, 0));
	p.fillRect(QRect(clip.left(), clip.top(), clip.width(), bandHeight), topGrad);

	QLinearGradient botGrad(
		QPointF(clip.left(), clip.bottom()),
		QPointF(clip.left(), clip.bottom() - bandHeight));
	QColor botTint = accent;
	botTint.setAlpha(Math::ClampInt(int(strength * (it->signedVelocity < 0 ? 58.0 : 32.0)), 0, 72));
	botGrad.setColorAt(0.0, botTint);
	botGrad.setColorAt(1.0, QColor(0, 0, 0, 0));
	p.fillRect(
		QRect(clip.left(), clip.bottom() - bandHeight, clip.width(), bandHeight),
		botGrad);

	// Subtle vertical speed-lines / shutter streak cues proportional to velocity.
	if (cfg.motionBlurDirectional && strength > 0.2) {
		const int alpha = Math::ClampInt(int(strength * 26.0), 4, 32);
		QColor streak(255, 255, 255, alpha);
		const int step = std::max(48, clip.width() / 14);
		for (int x = clip.left() + step / 2; x < clip.right(); x += step) {
			p.fillRect(QRect(x, clip.top(), 1, clip.height()), streak);
		}
	}

	p.restore();

	// Keep decaying smoothly until velocity settles.
	if (!it->decayScheduled) {
		it->decayScheduled = true;
		QPointer<QWidget> weak(widget);
		QTimer::singleShot(16, [weak] {
			if (!weak) {
				return;
			}
			auto &map = BlurStates();
			auto found = map.find(weak.data());
			if (found == map.end()) {
				return;
			}
			found->decayScheduled = false;
			found->blurY *= 0.65;
			found->signedVelocity *= 0.65;
			if (found->blurY < 0.35) {
				found->blurY = 0.0;
				found->signedVelocity = 0.0;
			}
			weak->update();
		});
	}
}

} // namespace Willwix::Fx
