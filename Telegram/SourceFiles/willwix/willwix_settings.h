/*
This file is part of Willwixgram (fork of Telegram Desktop).
*/
#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QMap>
#include <rpl/event_stream.h>

namespace Willwix {

inline constexpr auto kWillwixVersion = "1.0.0";
inline constexpr auto kDefaultCatalogUrl =
	"http://84.201.171.228:4789/catalog.json";

enum class GlassPreset : int {
	LiquidClear = 0,
	FrostedObsidian = 1,
	AppleFrost = 2,
	NeonCyber = 3,
	Minimal = 4,
	Custom = 5,
};

enum class DwmBackdropMode : int {
	Auto = 0,
	Acrylic = 1,
	Mica = 2,
	MicaAlt = 3,
	None = 4,
};

enum class WallpaperMode : int {
	Shader = 0,
	File = 1,
};

enum class ShaderPreset : int {
	AuroraLiquid = 0,
	ObsidianPlasma = 1,
	CyberNebula = 2,
	LiquidPrism = 3,
	MatrixHorizon = 4,
};

enum class EasingPreset : int {
	Default = 0,
	AppleSpring = 1,
	FluidSilk = 2,
	SnappyPro = 3,
	Bouncy = 4,
	Linear = 5,
	CustomBezier = 6,
};

struct SettingsData {
	// Liquid Glass
	bool liquidGlassEnabled = true;
	GlassPreset glassPreset = GlassPreset::LiquidClear;
	DwmBackdropMode dwmBackdrop = DwmBackdropMode::Acrylic;
	int glassBlurRadius = 24;          // 0..48
	int glassRefraction = 58;          // 0..100
	int glassOpacity = 32;             // 10..95 (%)
	int glassSpecular = 82;            // 0..100 (%)
	int glassWindowOpacity = 96;       // 78..100 (%)
	bool glassChromaticEdge = true;
	QString glassTintHex = QStringLiteral("#0c1322");
	QString glassAccentHex = QStringLiteral("#56c2ff");

	// Live Wallpapers
	bool liveWallpaperEnabled = true;
	WallpaperMode wallpaperMode = WallpaperMode::Shader;
	ShaderPreset shaderPreset = ShaderPreset::AuroraLiquid;
	QString customWallpaperPath;
	int wallpaperSpeed = 100;          // 10..250 (%)
	int wallpaperBrightness = 88;      // 20..150 (%)
	int wallpaperBlur = 0;             // 0..24 px
	bool wallpaperParallax = true;
	int wallpaperFps = 30;             // 15..60

	// Animations
	bool animationsCustomEnabled = true;
	bool disableAllAnimations = false;
	int animationSpeedPercent = 100;   // 25..250 (%)
	int animationSlowMultiplier = 1;   // 1..5
	EasingPreset easingPreset = EasingPreset::AppleSpring;
	double customBezierX1 = 0.22;
	double customBezierY1 = 1.00;
	double customBezierX2 = 0.36;
	double customBezierY2 = 1.00;

	// Motion Blur
	bool motionBlurEnabled = true;
	int motionBlurIntensity = 55;      // 0..100 (%)
	bool motionBlurScroll = true;
	bool motionBlurDirectional = true;
	int motionBlurThreshold = 8;       // 4..40 px/frame
	int motionBlurMaxRadius = 12;      // 2..24 px

	// Plugins & VPS Catalog
	QString catalogUrl = QString::fromLatin1(kDefaultCatalogUrl);
	QStringList extraCatalogUrls;
	bool pluginsAllowUnsigned = true;
	QString pythonExecutable = QStringLiteral("python");
	QMap<QString, bool> enabledPlugins;
};

class Settings final {
public:
	static Settings &Instance();

	void load();
	void save() const;
	void resetToDefaults();

	[[nodiscard]] bool exportToFile(const QString &path) const;
	[[nodiscard]] bool importFromFile(const QString &path);

	[[nodiscard]] const SettingsData &data() const {
		return _data;
	}
	[[nodiscard]] SettingsData &mutableData() {
		return _data;
	}

	void applyGlassPreset(GlassPreset preset);
	void notifyChanged(bool glass = false, bool wallpaper = false, bool anim = false, bool motion = false);

	[[nodiscard]] QString rootDir() const;
	[[nodiscard]] QString settingsFilePath() const;
	[[nodiscard]] QString pluginsDir() const;
	[[nodiscard]] QString pluginSettingsDir() const;

	[[nodiscard]] rpl::producer<> changes() const {
		return _changes.events();
	}
	[[nodiscard]] rpl::producer<> liquidGlassChanges() const {
		return _glassChanges.events();
	}
	[[nodiscard]] rpl::producer<> wallpaperChanges() const {
		return _wallpaperChanges.events();
	}
	[[nodiscard]] rpl::producer<> animationsChanges() const {
		return _animChanges.events();
	}
	[[nodiscard]] rpl::producer<> motionBlurChanges() const {
		return _motionChanges.events();
	}

private:
	Settings() = default;

	void clampAll();

	SettingsData _data;
	bool _loaded = false;
	rpl::event_stream<> _changes;
	rpl::event_stream<> _glassChanges;
	rpl::event_stream<> _wallpaperChanges;
	rpl::event_stream<> _animChanges;
	rpl::event_stream<> _motionChanges;
};

[[nodiscard]] QString GlassPresetName(GlassPreset preset);
[[nodiscard]] QString DwmBackdropName(DwmBackdropMode mode);
[[nodiscard]] QString ShaderPresetName(ShaderPreset preset);
[[nodiscard]] QString EasingPresetName(EasingPreset preset);

} // namespace Willwix
