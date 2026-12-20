/*
This file is part of Willwixgram (fork of Telegram Desktop).
*/
#include "willwix/willwix_settings.h"

#include "willwix/willwix_math.h"
#include "core/application.h"
#include "settings.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QStandardPaths>

namespace Willwix {
namespace {

[[nodiscard]] QJsonObject Serialize(const SettingsData &d) {
	QJsonObject root;
	root[QStringLiteral("schemaVersion")] = 1;

	QJsonObject glass;
	glass[QStringLiteral("enabled")] = d.liquidGlassEnabled;
	glass[QStringLiteral("preset")] = int(d.glassPreset);
	glass[QStringLiteral("dwmBackdrop")] = int(d.dwmBackdrop);
	glass[QStringLiteral("blurRadius")] = d.glassBlurRadius;
	glass[QStringLiteral("refraction")] = d.glassRefraction;
	glass[QStringLiteral("opacity")] = d.glassOpacity;
	glass[QStringLiteral("specular")] = d.glassSpecular;
	glass[QStringLiteral("windowOpacity")] = d.glassWindowOpacity;
	glass[QStringLiteral("chromaticEdge")] = d.glassChromaticEdge;
	glass[QStringLiteral("tintHex")] = d.glassTintHex;
	glass[QStringLiteral("accentHex")] = d.glassAccentHex;
	root[QStringLiteral("liquidGlass")] = glass;

	QJsonObject wp;
	wp[QStringLiteral("enabled")] = d.liveWallpaperEnabled;
	wp[QStringLiteral("mode")] = int(d.wallpaperMode);
	wp[QStringLiteral("shaderPreset")] = int(d.shaderPreset);
	wp[QStringLiteral("customPath")] = d.customWallpaperPath;
	wp[QStringLiteral("speed")] = d.wallpaperSpeed;
	wp[QStringLiteral("brightness")] = d.wallpaperBrightness;
	wp[QStringLiteral("blur")] = d.wallpaperBlur;
	wp[QStringLiteral("parallax")] = d.wallpaperParallax;
	wp[QStringLiteral("fps")] = d.wallpaperFps;
	root[QStringLiteral("wallpaper")] = wp;

	QJsonObject anim;
	anim[QStringLiteral("enabled")] = d.animationsCustomEnabled;
	anim[QStringLiteral("disableAll")] = d.disableAllAnimations;
	anim[QStringLiteral("speedPercent")] = d.animationSpeedPercent;
	anim[QStringLiteral("slowMultiplier")] = d.animationSlowMultiplier;
	anim[QStringLiteral("easingPreset")] = int(d.easingPreset);
	anim[QStringLiteral("bezierX1")] = d.customBezierX1;
	anim[QStringLiteral("bezierY1")] = d.customBezierY1;
	anim[QStringLiteral("bezierX2")] = d.customBezierX2;
	anim[QStringLiteral("bezierY2")] = d.customBezierY2;
	root[QStringLiteral("animations")] = anim;

	QJsonObject mb;
	mb[QStringLiteral("enabled")] = d.motionBlurEnabled;
	mb[QStringLiteral("intensity")] = d.motionBlurIntensity;
	mb[QStringLiteral("scroll")] = d.motionBlurScroll;
	mb[QStringLiteral("directional")] = d.motionBlurDirectional;
	mb[QStringLiteral("threshold")] = d.motionBlurThreshold;
	mb[QStringLiteral("maxRadius")] = d.motionBlurMaxRadius;
	root[QStringLiteral("motionBlur")] = mb;

	QJsonObject pl;
	pl[QStringLiteral("catalogUrl")] = d.catalogUrl;
	QJsonArray extras;
	for (const auto &url : d.extraCatalogUrls) {
		extras.append(url);
	}
	pl[QStringLiteral("extraCatalogUrls")] = extras;
	pl[QStringLiteral("allowUnsigned")] = d.pluginsAllowUnsigned;
	pl[QStringLiteral("pythonExecutable")] = d.pythonExecutable;
	QJsonObject enabledMap;
	for (auto it = d.enabledPlugins.cbegin(); it != d.enabledPlugins.cend(); ++it) {
		enabledMap[it.key()] = it.value();
	}
	pl[QStringLiteral("enabledPlugins")] = enabledMap;
	root[QStringLiteral("plugins")] = pl;

	return root;
}

void Deserialize(const QJsonObject &root, SettingsData &d) {
	if (const auto v = root.value(QStringLiteral("liquidGlass")); v.isObject()) {
		const auto o = v.toObject();
		d.liquidGlassEnabled = o.value(QStringLiteral("enabled")).toBool(d.liquidGlassEnabled);
		d.glassPreset = GlassPreset(o.value(QStringLiteral("preset")).toInt(int(d.glassPreset)));
		d.dwmBackdrop = DwmBackdropMode(o.value(QStringLiteral("dwmBackdrop")).toInt(int(d.dwmBackdrop)));
		d.glassBlurRadius = o.value(QStringLiteral("blurRadius")).toInt(d.glassBlurRadius);
		d.glassRefraction = o.value(QStringLiteral("refraction")).toInt(d.glassRefraction);
		d.glassOpacity = o.value(QStringLiteral("opacity")).toInt(d.glassOpacity);
		d.glassSpecular = o.value(QStringLiteral("specular")).toInt(d.glassSpecular);
		d.glassWindowOpacity = o.value(QStringLiteral("windowOpacity")).toInt(d.glassWindowOpacity);
		d.glassChromaticEdge = o.value(QStringLiteral("chromaticEdge")).toBool(d.glassChromaticEdge);
		d.glassTintHex = o.value(QStringLiteral("tintHex")).toString(d.glassTintHex);
		d.glassAccentHex = o.value(QStringLiteral("accentHex")).toString(d.glassAccentHex);
	}
	if (const auto v = root.value(QStringLiteral("wallpaper")); v.isObject()) {
		const auto o = v.toObject();
		d.liveWallpaperEnabled = o.value(QStringLiteral("enabled")).toBool(d.liveWallpaperEnabled);
		d.wallpaperMode = WallpaperMode(o.value(QStringLiteral("mode")).toInt(int(d.wallpaperMode)));
		d.shaderPreset = ShaderPreset(o.value(QStringLiteral("shaderPreset")).toInt(int(d.shaderPreset)));
		d.customWallpaperPath = o.value(QStringLiteral("customPath")).toString(d.customWallpaperPath);
		d.wallpaperSpeed = o.value(QStringLiteral("speed")).toInt(d.wallpaperSpeed);
		d.wallpaperBrightness = o.value(QStringLiteral("brightness")).toInt(d.wallpaperBrightness);
		d.wallpaperBlur = o.value(QStringLiteral("blur")).toInt(d.wallpaperBlur);
		d.wallpaperParallax = o.value(QStringLiteral("parallax")).toBool(d.wallpaperParallax);
		d.wallpaperFps = o.value(QStringLiteral("fps")).toInt(d.wallpaperFps);
	}
	if (const auto v = root.value(QStringLiteral("animations")); v.isObject()) {
		const auto o = v.toObject();
		d.animationsCustomEnabled = o.value(QStringLiteral("enabled")).toBool(d.animationsCustomEnabled);
		d.disableAllAnimations = o.value(QStringLiteral("disableAll")).toBool(d.disableAllAnimations);
		d.animationSpeedPercent = o.value(QStringLiteral("speedPercent")).toInt(d.animationSpeedPercent);
		d.animationSlowMultiplier = o.value(QStringLiteral("slowMultiplier")).toInt(d.animationSlowMultiplier);
		d.easingPreset = EasingPreset(o.value(QStringLiteral("easingPreset")).toInt(int(d.easingPreset)));
		d.customBezierX1 = o.value(QStringLiteral("bezierX1")).toDouble(d.customBezierX1);
		d.customBezierY1 = o.value(QStringLiteral("bezierY1")).toDouble(d.customBezierY1);
		d.customBezierX2 = o.value(QStringLiteral("bezierX2")).toDouble(d.customBezierX2);
		d.customBezierY2 = o.value(QStringLiteral("bezierY2")).toDouble(d.customBezierY2);
	}
	if (const auto v = root.value(QStringLiteral("motionBlur")); v.isObject()) {
		const auto o = v.toObject();
		d.motionBlurEnabled = o.value(QStringLiteral("enabled")).toBool(d.motionBlurEnabled);
		d.motionBlurIntensity = o.value(QStringLiteral("intensity")).toInt(d.motionBlurIntensity);
		d.motionBlurScroll = o.value(QStringLiteral("scroll")).toBool(d.motionBlurScroll);
		d.motionBlurDirectional = o.value(QStringLiteral("directional")).toBool(d.motionBlurDirectional);
		d.motionBlurThreshold = o.value(QStringLiteral("threshold")).toInt(d.motionBlurThreshold);
		d.motionBlurMaxRadius = o.value(QStringLiteral("maxRadius")).toInt(d.motionBlurMaxRadius);
	}
	if (const auto v = root.value(QStringLiteral("plugins")); v.isObject()) {
		const auto o = v.toObject();
		d.catalogUrl = o.value(QStringLiteral("catalogUrl")).toString(d.catalogUrl).trimmed();
		if (d.catalogUrl.isEmpty()) {
			d.catalogUrl = QString::fromLatin1(kDefaultCatalogUrl);
		}
		d.extraCatalogUrls.clear();
		for (const auto &item : o.value(QStringLiteral("extraCatalogUrls")).toArray()) {
			const auto s = item.toString().trimmed();
			if (!s.isEmpty()) {
				d.extraCatalogUrls.append(s);
			}
		}
		d.pluginsAllowUnsigned = o.value(QStringLiteral("allowUnsigned")).toBool(d.pluginsAllowUnsigned);
		d.pythonExecutable = o.value(QStringLiteral("pythonExecutable")).toString(d.pythonExecutable);
		d.enabledPlugins.clear();
		const auto enabledMap = o.value(QStringLiteral("enabledPlugins")).toObject();
		for (auto it = enabledMap.begin(); it != enabledMap.end(); ++it) {
			d.enabledPlugins.insert(it.key(), it.value().toBool(true));
		}
	}
}

} // namespace

Settings &Settings::Instance() {
	static Settings instance;
	return instance;
}

QString Settings::rootDir() const {
	QString base = cWorkingDir();
	if (base.isEmpty()) {
		base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	}
	QDir dir(base);
	const auto full = dir.filePath(QStringLiteral("tdata/willwix"));
	QDir().mkpath(full);
	return full;
}

QString Settings::settingsFilePath() const {
	return QDir(rootDir()).filePath(QStringLiteral("settings.json"));
}

QString Settings::pluginsDir() const {
	const auto path = QDir(rootDir()).filePath(QStringLiteral("plugins"));
	QDir().mkpath(path);
	return path;
}

QString Settings::pluginSettingsDir() const {
	const auto path = QDir(rootDir()).filePath(QStringLiteral("plugin_settings"));
	QDir().mkpath(path);
	return path;
}

void Settings::clampAll() {
	_data.glassPreset = GlassPreset(Math::ClampInt(int(_data.glassPreset), 0, 5));
	_data.dwmBackdrop = DwmBackdropMode(Math::ClampInt(int(_data.dwmBackdrop), 0, 4));
	_data.glassBlurRadius = Math::ClampInt(_data.glassBlurRadius, 0, 48);
	_data.glassRefraction = Math::ClampInt(_data.glassRefraction, 0, 100);
	_data.glassOpacity = Math::ClampInt(_data.glassOpacity, 10, 95);
	_data.glassSpecular = Math::ClampInt(_data.glassSpecular, 0, 100);
	_data.glassWindowOpacity = Math::ClampInt(_data.glassWindowOpacity, 78, 100);
	if (!Math::ParseHexColor(_data.glassTintHex.toStdString()).valid) {
		_data.glassTintHex = QStringLiteral("#0c1322");
	}
	if (!Math::ParseHexColor(_data.glassAccentHex.toStdString()).valid) {
		_data.glassAccentHex = QStringLiteral("#56c2ff");
	}

	_data.wallpaperMode = WallpaperMode(Math::ClampInt(int(_data.wallpaperMode), 0, 1));
	_data.shaderPreset = ShaderPreset(Math::ClampInt(int(_data.shaderPreset), 0, 4));
	_data.wallpaperSpeed = Math::ClampInt(_data.wallpaperSpeed, 10, 250);
	_data.wallpaperBrightness = Math::ClampInt(_data.wallpaperBrightness, 20, 150);
	_data.wallpaperBlur = Math::ClampInt(_data.wallpaperBlur, 0, 24);
	_data.wallpaperFps = Math::ClampInt(_data.wallpaperFps, 15, 60);

	_data.animationSpeedPercent = Math::ClampInt(_data.animationSpeedPercent, 25, 250);
	_data.animationSlowMultiplier = Math::ClampInt(_data.animationSlowMultiplier, 1, 5);
	_data.easingPreset = EasingPreset(Math::ClampInt(int(_data.easingPreset), 0, 6));
	_data.customBezierX1 = Math::Clamp(_data.customBezierX1, 0.0, 1.0);
	_data.customBezierY1 = Math::Clamp(_data.customBezierY1, -1.5, 2.5);
	_data.customBezierX2 = Math::Clamp(_data.customBezierX2, 0.0, 1.0);
	_data.customBezierY2 = Math::Clamp(_data.customBezierY2, -1.5, 2.5);

	_data.motionBlurIntensity = Math::ClampInt(_data.motionBlurIntensity, 0, 100);
	_data.motionBlurThreshold = Math::ClampInt(_data.motionBlurThreshold, 4, 40);
	_data.motionBlurMaxRadius = Math::ClampInt(_data.motionBlurMaxRadius, 2, 24);
}

void Settings::load() {
	if (_loaded) {
		return;
	}
	_loaded = true;
	QFile f(settingsFilePath());
	if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
		clampAll();
		save();
		return;
	}
	QJsonParseError err;
	const auto doc = QJsonDocument::fromJson(f.readAll(), &err);
	if (err.error == QJsonParseError::NoError && doc.isObject()) {
		Deserialize(doc.object(), _data);
	}
	clampAll();
}

void Settings::save() const {
	QFile f(settingsFilePath());
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		return;
	}
	const QJsonDocument doc(Serialize(_data));
	f.write(doc.toJson(QJsonDocument::Indented));
}

void Settings::resetToDefaults() {
	_data = SettingsData();
	clampAll();
	save();
	notifyChanged(true, true, true, true);
}

bool Settings::exportToFile(const QString &path) const {
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		return false;
	}
	const QJsonDocument doc(Serialize(_data));
	return f.write(doc.toJson(QJsonDocument::Indented)) > 0;
}

bool Settings::importFromFile(const QString &path) {
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return false;
	}
	QJsonParseError err;
	const auto doc = QJsonDocument::fromJson(f.readAll(), &err);
	if (err.error != QJsonParseError::NoError || !doc.isObject()) {
		return false;
	}
	SettingsData next;
	Deserialize(doc.object(), next);
	_data = std::move(next);
	clampAll();
	save();
	notifyChanged(true, true, true, true);
	return true;
}

void Settings::applyGlassPreset(GlassPreset preset) {
	_data.glassPreset = preset;
	_data.liquidGlassEnabled = true;
	switch (preset) {
	case GlassPreset::LiquidClear:
		_data.dwmBackdrop = DwmBackdropMode::Acrylic;
		_data.glassBlurRadius = 26;
		_data.glassRefraction = 58;
		_data.glassOpacity = 32;
		_data.glassSpecular = 82;
		_data.glassWindowOpacity = 96;
		_data.glassChromaticEdge = true;
		_data.glassTintHex = QStringLiteral("#0c1322");
		_data.glassAccentHex = QStringLiteral("#56c2ff");
		break;
	case GlassPreset::FrostedObsidian:
		_data.dwmBackdrop = DwmBackdropMode::MicaAlt;
		_data.glassBlurRadius = 32;
		_data.glassRefraction = 34;
		_data.glassOpacity = 54;
		_data.glassSpecular = 55;
		_data.glassWindowOpacity = 98;
		_data.glassChromaticEdge = false;
		_data.glassTintHex = QStringLiteral("#090b10");
		_data.glassAccentHex = QStringLiteral("#8b7dff");
		break;
	case GlassPreset::AppleFrost:
		_data.dwmBackdrop = DwmBackdropMode::Acrylic;
		_data.glassBlurRadius = 38;
		_data.glassRefraction = 68;
		_data.glassOpacity = 26;
		_data.glassSpecular = 92;
		_data.glassWindowOpacity = 94;
		_data.glassChromaticEdge = true;
		_data.glassTintHex = QStringLiteral("#131d2e");
		_data.glassAccentHex = QStringLiteral("#38bdf8");
		break;
	case GlassPreset::NeonCyber:
		_data.dwmBackdrop = DwmBackdropMode::Acrylic;
		_data.glassBlurRadius = 20;
		_data.glassRefraction = 48;
		_data.glassOpacity = 42;
		_data.glassSpecular = 95;
		_data.glassWindowOpacity = 95;
		_data.glassChromaticEdge = true;
		_data.glassTintHex = QStringLiteral("#0e0720");
		_data.glassAccentHex = QStringLiteral("#f43f97");
		break;
	case GlassPreset::Minimal:
		_data.dwmBackdrop = DwmBackdropMode::Mica;
		_data.glassBlurRadius = 14;
		_data.glassRefraction = 12;
		_data.glassOpacity = 68;
		_data.glassSpecular = 25;
		_data.glassWindowOpacity = 100;
		_data.glassChromaticEdge = false;
		_data.glassTintHex = QStringLiteral("#0f1117");
		_data.glassAccentHex = QStringLiteral("#60a5fa");
		break;
	case GlassPreset::Custom:
		break;
	}
	clampAll();
	save();
	notifyChanged(true, false, false, false);
}

void Settings::notifyChanged(bool glass, bool wallpaper, bool anim, bool motion) {
	clampAll();
	save();
	_changes.fire({});
	if (glass) {
		_glassChanges.fire({});
	}
	if (wallpaper) {
		_wallpaperChanges.fire({});
	}
	if (anim) {
		_animChanges.fire({});
	}
	if (motion) {
		_motionChanges.fire({});
	}
}

QString GlassPresetName(GlassPreset preset) {
	switch (preset) {
	case GlassPreset::LiquidClear: return QStringLiteral("Liquid Glass Clear");
	case GlassPreset::FrostedObsidian: return QStringLiteral("Frosted Obsidian");
	case GlassPreset::AppleFrost: return QStringLiteral("Apple Frost iOS 26");
	case GlassPreset::NeonCyber: return QStringLiteral("Neon Cyber");
	case GlassPreset::Minimal: return QStringLiteral("Minimal Glass");
	case GlassPreset::Custom: return QStringLiteral("Custom");
	}
	return QStringLiteral("Liquid Glass Clear");
}

QString DwmBackdropName(DwmBackdropMode mode) {
	switch (mode) {
	case DwmBackdropMode::Auto: return QStringLiteral("Auto");
	case DwmBackdropMode::Acrylic: return QStringLiteral("Acrylic (Liquid Blur)");
	case DwmBackdropMode::Mica: return QStringLiteral("Mica");
	case DwmBackdropMode::MicaAlt: return QStringLiteral("Mica Tabbed");
	case DwmBackdropMode::None: return QStringLiteral("Off");
	}
	return QStringLiteral("Acrylic (Liquid Blur)");
}

QString ShaderPresetName(ShaderPreset preset) {
	switch (preset) {
	case ShaderPreset::AuroraLiquid: return QStringLiteral("Aurora Liquid");
	case ShaderPreset::ObsidianPlasma: return QStringLiteral("Obsidian Plasma");
	case ShaderPreset::CyberNebula: return QStringLiteral("Cyber Nebula");
	case ShaderPreset::LiquidPrism: return QStringLiteral("Liquid Prism");
	case ShaderPreset::MatrixHorizon: return QStringLiteral("Matrix Horizon");
	}
	return QStringLiteral("Aurora Liquid");
}

QString EasingPresetName(EasingPreset preset) {
	switch (preset) {
	case EasingPreset::Default: return QStringLiteral("Telegram Default");
	case EasingPreset::AppleSpring: return QStringLiteral("Apple Spring");
	case EasingPreset::FluidSilk: return QStringLiteral("Fluid Silk");
	case EasingPreset::SnappyPro: return QStringLiteral("Snappy Pro");
	case EasingPreset::Bouncy: return QStringLiteral("Bouncy");
	case EasingPreset::Linear: return QStringLiteral("Linear");
	case EasingPreset::CustomBezier: return QStringLiteral("Custom Cubic-Bezier");
	}
	return QStringLiteral("Apple Spring");
}

} // namespace Willwix
