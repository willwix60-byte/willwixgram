/*
This file is part of Willwixgram (fork of Telegram Desktop).
exteraGram-inspired Plugin Runtime: supports native .wwgplugin (JSON+Rules)
and Python .plugin (BasePlugin / create_settings / on_send_message_hook).
*/
#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QJsonValue>
#include <QtCore/QMap>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <rpl/event_stream.h>

#include <vector>

namespace Willwix::Plugins {

enum class PluginFormat {
	NativeJson,    // .wwgplugin — zero-dependency native C++ runtime
	PythonExtera,  // .plugin — exteraGram-style Python BasePlugin via willwix_pyhost.py
};

enum class SettingType {
	Header,
	Switch,
	Input,
	Slider,
	Divider,
	Text,
};

struct PluginSettingItem {
	SettingType type = SettingType::Text;
	QString key;
	QString label;
	QString description;
	QJsonValue defaultValue;
	int min = 0;
	int max = 100;
	int step = 1;
	QString unit;
};

struct SlashCommandRule {
	QString trigger;        // e.g. "/shrug"
	QString templateText;   // e.g. "{args} ¯\\_(ツ)_/¯"
	QString transform;      // "", "mock", "wide", "reverse", "upper", "clap"
	bool localToastOnly = false;
};

struct TextTransformRule {
	QString enabledSettingKey;
	QString mode;           // "prefix", "suffix", "replace", "mock", "wide"
	QString value;          // literal or "{setting:key}"
	QString replaceWith;
};

struct InstalledPlugin {
	QString id;
	QString name;
	QString version;
	QString author;
	QString description;
	QString category;
	QString filePath;
	QString sha256;
	PluginFormat format = PluginFormat::NativeJson;
	bool enabled = true;
	std::vector<PluginSettingItem> settingsSchema;
	std::vector<SlashCommandRule> commands;
	std::vector<TextTransformRule> transforms;
};

struct OutgoingHookResult {
	bool allowSend = true;
	bool modified = false;
	QString toastMessage;
};

class Manager final {
public:
	static Manager &Instance();

	void reload();

	[[nodiscard]] const std::vector<InstalledPlugin> &plugins() const {
		return _plugins;
	}
	[[nodiscard]] const InstalledPlugin *findById(const QString &id) const;
	[[nodiscard]] int enabledCount() const;

	bool setPluginEnabled(const QString &id, bool enabled);
	bool uninstallPlugin(const QString &id, QString *errorOut = nullptr);
	bool importPluginFile(const QString &sourcePath, QString *errorOut = nullptr);
	bool installPluginBytes(
		const QString &suggestedFilename,
		const QByteArray &bytes,
		const QString &expectedSha256,
		QString *errorOut = nullptr);

	[[nodiscard]] QJsonValue getPluginSetting(
		const QString &pluginId,
		const QString &key,
		const QJsonValue &fallback = {}) const;
	void setPluginSetting(
		const QString &pluginId,
		const QString &key,
		const QJsonValue &value);

	[[nodiscard]] OutgoingHookResult processOutgoingMessage(QString &text);

	[[nodiscard]] rpl::producer<> changed() const {
		return _changed.events();
	}

private:
	Manager() = default;

	[[nodiscard]] QString pluginSettingsPath(const QString &pluginId) const;
	[[nodiscard]] QString pyHostScriptPath() const;
	void ensurePyHostScript() const;
	[[nodiscard]] bool parseNativePlugin(
		const QString &filePath,
		const QByteArray &bytes,
		InstalledPlugin &out) const;
	[[nodiscard]] bool parsePythonPlugin(
		const QString &filePath,
		const QByteArray &bytes,
		InstalledPlugin &out) const;
	void runPythonSendHook(
		const InstalledPlugin &plugin,
		QString &text,
		OutgoingHookResult &result) const;

	std::vector<InstalledPlugin> _plugins;
	rpl::event_stream<> _changed;
};

} // namespace Willwix::Plugins
