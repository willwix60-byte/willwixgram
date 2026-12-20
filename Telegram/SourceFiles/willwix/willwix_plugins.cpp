/*
This file is part of Willwixgram (fork of Telegram Desktop).
*/
#include "willwix/willwix_plugins.h"

#include "willwix/willwix_math.h"
#include "willwix/willwix_settings.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QProcess>
#include <QtCore/QRegularExpression>

#include <algorithm>

namespace Willwix::Plugins {
namespace {

constexpr int kMaxPluginSizeBytes = 5 * 1024 * 1024;

[[nodiscard]] QString ComputeSha256Hex(const QByteArray &bytes) {
	return QString::fromLatin1(
		QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

[[nodiscard]] QString ApplyTransformMode(const QString &mode, const QString &input) {
	if (mode == QStringLiteral("mock")) {
		QString out;
		out.reserve(input.size());
		bool upper = false;
		for (const QChar ch : input) {
			if (ch.isLetter()) {
				out.append(upper ? ch.toUpper() : ch.toLower());
				upper = !upper;
			} else {
				out.append(ch);
			}
		}
		return out;
	}
	if (mode == QStringLiteral("wide")) {
		QString out;
		out.reserve(input.size() * 2);
		for (const QChar ch : input) {
			const ushort code = ch.unicode();
			if (code >= 0x21 && code <= 0x7E) {
				out.append(QChar(code + 0xFEE0));
			} else if (code == 0x20) {
				out.append(QChar(0x3000));
			} else {
				out.append(ch);
			}
		}
		return out;
	}
	if (mode == QStringLiteral("reverse")) {
		QString out = input;
		std::reverse(out.begin(), out.end());
		return out;
	}
	if (mode == QStringLiteral("upper")) {
		return input.toUpper();
	}
	if (mode == QStringLiteral("clap")) {
		const auto parts = input.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
		return parts.join(QStringLiteral(" \xF0\x9F\x91\x8F "));
	}
	return input;
}

[[nodiscard]] QString ExtractPyMetadata(const QString &src, const QString &varName) {
	const QRegularExpression re(
		QStringLiteral("^\\s*%1\\s*=\\s*[\"']([^\"'\\r\\n]+)[\"']").arg(varName),
		QRegularExpression::MultilineOption);
	const auto m = re.match(src);
	return m.hasMatch() ? m.captured(1).trimmed() : QString();
}

const char *kPyHostScript = R"PY(# Willwixgram exteraGram-compatible Python Plugin Bridge
import importlib.machinery
import importlib.util
import json
import sys

class HookStrategy:
    DEFAULT = 0
    MODIFY = 1
    CANCEL = 2

class HookResult:
    def __init__(self, strategy=HookStrategy.DEFAULT, params=None, toast=None):
        self.strategy = strategy
        self.params = params
        self.toast = toast

class BasePlugin:
    def __init__(self):
        self._settings = {}
    def get_setting(self, key, default=None):
        return self._settings.get(key, default)
    def set_setting(self, key, value):
        self._settings[key] = value
    def on_plugin_load(self):
        pass
    def on_plugin_unload(self):
        pass
    def create_settings(self):
        return []
    def on_send_message_hook(self, account, params):
        return HookResult(HookStrategy.DEFAULT)

def Header(text): return {"type": "header", "label": str(text)}
def Divider(text=""): return {"type": "divider", "label": str(text)}
def Text(text): return {"type": "text", "label": str(text)}
def Switch(key, text, default=False, subtext=""):
    return {"type": "switch", "key": str(key), "label": str(text), "default": bool(default), "description": str(subtext)}
def Input(key, text, default="", subtext=""):
    return {"type": "input", "key": str(key), "label": str(text), "default": str(default), "description": str(subtext)}
def Slider(key, text, min_val=0, max_val=100, default=50, step=1, unit=""):
    return {"type": "slider", "key": str(key), "label": str(text), "min": int(min_val), "max": int(max_val), "default": int(default), "step": int(step), "unit": str(unit)}

def load_plugin_instance(path, settings):
    # Inject exteraGram-compatible shims into module namespace
    import types
    base_mod = types.ModuleType("base_plugin")
    base_mod.BasePlugin = BasePlugin
    base_mod.HookResult = HookResult
    base_mod.HookStrategy = HookStrategy
    sys.modules["base_plugin"] = base_mod

    ui_mod = types.ModuleType("ui.settings")
    ui_mod.Header = Header
    ui_mod.Divider = Divider
    ui_mod.Text = Text
    ui_mod.Switch = Switch
    ui_mod.Input = Input
    ui_mod.Slider = Slider
    ui_pkg = types.ModuleType("ui")
    ui_pkg.settings = ui_mod
    sys.modules["ui"] = ui_pkg
    sys.modules["ui.settings"] = ui_mod

    loader = importlib.machinery.SourceFileLoader("wwg_user_plugin", path)
    spec = importlib.util.spec_from_loader("wwg_user_plugin", loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    for obj in vars(mod).values():
        if isinstance(obj, type) and issubclass(obj, BasePlugin) and obj is not BasePlugin:
            inst = obj()
            inst._settings = dict(settings or {})
            inst.on_plugin_load()
            return inst
    return None

def main():
    req = json.loads(sys.stdin.read() or "{}")
    action = req.get("action")
    path = req.get("plugin")
    settings = req.get("settings") or {}
    inst = load_plugin_instance(path, settings)
    if inst is None:
        print(json.dumps({"ok": False, "error": "No BasePlugin subclass found"}))
        return
    if action == "schema":
        schema = inst.create_settings() or []
        print(json.dumps({"ok": True, "schema": schema}))
    elif action == "on_send_message":
        params = {"message": req.get("text", "")}
        res = inst.on_send_message_hook(0, params)
        strategy = getattr(res, "strategy", HookStrategy.DEFAULT) if res else HookStrategy.DEFAULT
        out_params = getattr(res, "params", None) if res else None
        new_text = out_params.get("message", params["message"]) if isinstance(out_params, dict) else params["message"]
        toast = getattr(res, "toast", None) if res else None
        print(json.dumps({"ok": True, "strategy": int(strategy), "text": str(new_text), "toast": toast or ""}))
    else:
        print(json.dumps({"ok": False, "error": "Unknown action"}))

if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        print(json.dumps({"ok": False, "error": str(exc)}))
)PY";

} // namespace

Manager &Manager::Instance() {
	static Manager inst;
	return inst;
}

QString Manager::pluginSettingsPath(const QString &pluginId) const {
	return QDir(Settings::Instance().pluginSettingsDir())
		.filePath(pluginId + QStringLiteral(".json"));
}

QString Manager::pyHostScriptPath() const {
	return QDir(Settings::Instance().rootDir())
		.filePath(QStringLiteral("willwix_pyhost.py"));
}

void Manager::ensurePyHostScript() const {
	QFile f(pyHostScriptPath());
	if (!f.exists() && f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		f.write(kPyHostScript);
	}
}

bool Manager::parseNativePlugin(
		const QString &filePath,
		const QByteArray &bytes,
		InstalledPlugin &out) const {
	QJsonParseError err;
	const auto doc = QJsonDocument::fromJson(bytes, &err);
	if (err.error != QJsonParseError::NoError || !doc.isObject()) {
		return false;
	}
	const auto o = doc.object();
	const auto id = o.value(QStringLiteral("id")).toString().trimmed().toLower();
	const auto name = o.value(QStringLiteral("name")).toString().trimmed();
	if (!Math::IsValidPluginId(id.toStdString()) || name.isEmpty()) {
		return false;
	}

	out.id = id;
	out.name = name;
	out.version = o.value(QStringLiteral("version")).toString(QStringLiteral("1.0.0"));
	out.author = o.value(QStringLiteral("author")).toString(QStringLiteral("Unknown"));
	out.description = o.value(QStringLiteral("description")).toString();
	out.category = o.value(QStringLiteral("category")).toString(QStringLiteral("utility"));
	out.filePath = filePath;
	out.sha256 = ComputeSha256Hex(bytes);
	out.format = PluginFormat::NativeJson;

	for (const auto &v : o.value(QStringLiteral("settings")).toArray()) {
		if (!v.isObject()) {
			continue;
		}
		const auto so = v.toObject();
		PluginSettingItem item;
		const auto t = so.value(QStringLiteral("type")).toString().toLower();
		if (t == QStringLiteral("header")) item.type = SettingType::Header;
		else if (t == QStringLiteral("switch")) item.type = SettingType::Switch;
		else if (t == QStringLiteral("input")) item.type = SettingType::Input;
		else if (t == QStringLiteral("slider")) item.type = SettingType::Slider;
		else if (t == QStringLiteral("divider")) item.type = SettingType::Divider;
		else item.type = SettingType::Text;

		item.key = so.value(QStringLiteral("key")).toString();
		item.label = so.value(QStringLiteral("label")).toString();
		item.description = so.value(QStringLiteral("description")).toString();
		item.defaultValue = so.value(QStringLiteral("default"));
		item.min = so.value(QStringLiteral("min")).toInt(0);
		item.max = so.value(QStringLiteral("max")).toInt(100);
		item.step = std::max(1, so.value(QStringLiteral("step")).toInt(1));
		item.unit = so.value(QStringLiteral("unit")).toString();
		out.settingsSchema.push_back(std::move(item));
	}

	for (const auto &v : o.value(QStringLiteral("commands")).toArray()) {
		if (!v.isObject()) {
			continue;
		}
		const auto co = v.toObject();
		SlashCommandRule rule;
		rule.trigger = co.value(QStringLiteral("trigger")).toString().trimmed();
		rule.templateText = co.value(QStringLiteral("template")).toString();
		rule.transform = co.value(QStringLiteral("transform")).toString().toLower();
		rule.localToastOnly = co.value(QStringLiteral("localToastOnly")).toBool(false);
		if (!rule.trigger.isEmpty()) {
			out.commands.push_back(std::move(rule));
		}
	}

	for (const auto &v : o.value(QStringLiteral("transforms")).toArray()) {
		if (!v.isObject()) {
			continue;
		}
		const auto to = v.toObject();
		TextTransformRule rule;
		rule.enabledSettingKey = to.value(QStringLiteral("enabledSettingKey")).toString();
		rule.mode = to.value(QStringLiteral("mode")).toString().toLower();
		rule.value = to.value(QStringLiteral("value")).toString();
		rule.replaceWith = to.value(QStringLiteral("replaceWith")).toString();
		if (!rule.mode.isEmpty()) {
			out.transforms.push_back(std::move(rule));
		}
	}

	return true;
}

bool Manager::parsePythonPlugin(
		const QString &filePath,
		const QByteArray &bytes,
		InstalledPlugin &out) const {
	const auto src = QString::fromUtf8(bytes);
	QString id = ExtractPyMetadata(src, QStringLiteral("__id__")).toLower();
	if (id.isEmpty()) {
		id = QFileInfo(filePath).baseName().toLower();
	}
	if (!Math::IsValidPluginId(id.toStdString())) {
		return false;
	}
	out.id = id;
	out.name = ExtractPyMetadata(src, QStringLiteral("__name__"));
	if (out.name.isEmpty()) {
		out.name = id;
	}
	out.version = ExtractPyMetadata(src, QStringLiteral("__version__"));
	if (out.version.isEmpty()) {
		out.version = QStringLiteral("1.0.0");
	}
	out.author = ExtractPyMetadata(src, QStringLiteral("__author__"));
	if (out.author.isEmpty()) {
		out.author = QStringLiteral("Community");
	}
	out.description = ExtractPyMetadata(src, QStringLiteral("__description__"));
	out.category = QStringLiteral("python");
	out.filePath = filePath;
	out.sha256 = ComputeSha256Hex(bytes);
	out.format = PluginFormat::PythonExtera;

	// Query schema from Python host if available (fast bounded call).
	ensurePyHostScript();
	QProcess proc;
	proc.start(
		Settings::Instance().data().pythonExecutable,
		{ pyHostScriptPath() });
	if (proc.waitForStarted(600)) {
		QJsonObject req;
		req[QStringLiteral("action")] = QStringLiteral("schema");
		req[QStringLiteral("plugin")] = filePath;
		proc.write(QJsonDocument(req).toJson(QJsonDocument::Compact));
		proc.closeWriteChannel();
		if (proc.waitForFinished(1200)) {
			const auto doc = QJsonDocument::fromJson(proc.readAllStandardOutput());
			if (doc.isObject() && doc.object().value(QStringLiteral("ok")).toBool()) {
				for (const auto &v : doc.object().value(QStringLiteral("schema")).toArray()) {
					if (!v.isObject()) continue;
					const auto so = v.toObject();
					PluginSettingItem item;
					const auto t = so.value(QStringLiteral("type")).toString().toLower();
					if (t == QStringLiteral("header")) item.type = SettingType::Header;
					else if (t == QStringLiteral("switch")) item.type = SettingType::Switch;
					else if (t == QStringLiteral("input")) item.type = SettingType::Input;
					else if (t == QStringLiteral("slider")) item.type = SettingType::Slider;
					else if (t == QStringLiteral("divider")) item.type = SettingType::Divider;
					else item.type = SettingType::Text;
					item.key = so.value(QStringLiteral("key")).toString();
					item.label = so.value(QStringLiteral("label")).toString();
					item.description = so.value(QStringLiteral("description")).toString();
					item.defaultValue = so.value(QStringLiteral("default"));
					item.min = so.value(QStringLiteral("min")).toInt(0);
					item.max = so.value(QStringLiteral("max")).toInt(100);
					item.step = std::max(1, so.value(QStringLiteral("step")).toInt(1));
					item.unit = so.value(QStringLiteral("unit")).toString();
					out.settingsSchema.push_back(std::move(item));
				}
			}
		} else {
			proc.kill();
		}
	}
	return true;
}

void Manager::reload() {
	_plugins.clear();
	ensurePyHostScript();

	const QDir dir(Settings::Instance().pluginsDir());
	const auto entries = dir.entryInfoList(
		{ QStringLiteral("*.wwgplugin"), QStringLiteral("*.plugin") },
		QDir::Files | QDir::Readable,
		QDir::Name);

	const auto &enabledMap = Settings::Instance().data().enabledPlugins;

	for (const auto &info : entries) {
		if (info.size() <= 0 || info.size() > kMaxPluginSizeBytes) {
			continue;
		}
		QFile f(info.absoluteFilePath());
		if (!f.open(QIODevice::ReadOnly)) {
			continue;
		}
		const QByteArray bytes = f.readAll();
		InstalledPlugin plugin;
		const bool ok = info.suffix().compare(QStringLiteral("plugin"), Qt::CaseInsensitive) == 0
			? parsePythonPlugin(info.absoluteFilePath(), bytes, plugin)
			: parseNativePlugin(info.absoluteFilePath(), bytes, plugin);
		if (!ok) {
			continue;
		}
		plugin.enabled = enabledMap.value(plugin.id, true);
		_plugins.push_back(std::move(plugin));
	}

	_changed.fire({});
}

const InstalledPlugin *Manager::findById(const QString &id) const {
	for (const auto &p : _plugins) {
		if (p.id == id) {
			return &p;
		}
	}
	return nullptr;
}

int Manager::enabledCount() const {
	int count = 0;
	for (const auto &p : _plugins) {
		if (p.enabled) {
			++count;
		}
	}
	return count;
}

bool Manager::setPluginEnabled(const QString &id, bool enabled) {
	for (auto &p : _plugins) {
		if (p.id == id) {
			p.enabled = enabled;
			Settings::Instance().mutableData().enabledPlugins.insert(id, enabled);
			Settings::Instance().notifyChanged();
			_changed.fire({});
			return true;
		}
	}
	return false;
}

bool Manager::uninstallPlugin(const QString &id, QString *errorOut) {
	const auto *found = findById(id);
	if (!found) {
		if (errorOut) *errorOut = QStringLiteral("Плагин не найден.");
		return false;
	}
	if (!QFile::remove(found->filePath)) {
		if (errorOut) *errorOut = QStringLiteral("Не удалось удалить файл плагина.");
		return false;
	}
	Settings::Instance().mutableData().enabledPlugins.remove(id);
	Settings::Instance().notifyChanged();
	reload();
	return true;
}

bool Manager::importPluginFile(const QString &sourcePath, QString *errorOut) {
	QFile f(sourcePath);
	if (!f.open(QIODevice::ReadOnly)) {
		if (errorOut) *errorOut = QStringLiteral("Не удалось открыть выбранный файл.");
		return false;
	}
	const QByteArray bytes = f.readAll();
	return installPluginBytes(QFileInfo(sourcePath).fileName(), bytes, QString(), errorOut);
}

bool Manager::installPluginBytes(
		const QString &suggestedFilename,
		const QByteArray &bytes,
		const QString &expectedSha256,
		QString *errorOut) {
	if (bytes.isEmpty() || bytes.size() > kMaxPluginSizeBytes) {
		if (errorOut) *errorOut = QStringLiteral("Некорректный размер файла плагина.");
		return false;
	}

	const QString actualHash = ComputeSha256Hex(bytes);
	if (!expectedSha256.isEmpty()) {
		if (actualHash.compare(expectedSha256.trimmed(), Qt::CaseInsensitive) != 0) {
			if (errorOut) {
				*errorOut = QStringLiteral("Ошибка проверки SHA-256 контрольной суммы!");
			}
			return false;
		}
	} else if (!Settings::Instance().data().pluginsAllowUnsigned) {
		if (errorOut) {
			*errorOut = QStringLiteral("Установка плагинов без SHA-256 запрещена в настройках.");
		}
		return false;
	}

	const bool isPy = suggestedFilename.endsWith(QStringLiteral(".plugin"), Qt::CaseInsensitive);
	InstalledPlugin parsed;
	const bool valid = isPy
		? parsePythonPlugin(suggestedFilename, bytes, parsed)
		: parseNativePlugin(suggestedFilename, bytes, parsed);
	if (!valid) {
		if (errorOut) {
			*errorOut = QStringLiteral("Файл не является корректным плагином Willwixgram (.wwgplugin / .plugin).");
		}
		return false;
	}

	const QString ext = isPy ? QStringLiteral(".plugin") : QStringLiteral(".wwgplugin");
	const QString destPath = QDir(Settings::Instance().pluginsDir()).filePath(parsed.id + ext);
	const QString tmpPath = destPath + QStringLiteral(".tmp");

	QFile out(tmpPath);
	if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		if (errorOut) *errorOut = QStringLiteral("Ошибка записи файла плагина.");
		return false;
	}
	if (out.write(bytes) != bytes.size()) {
		out.close();
		QFile::remove(tmpPath);
		if (errorOut) *errorOut = QStringLiteral("Неполная запись файла плагина.");
		return false;
	}
	out.close();

	QFile::remove(destPath);
	if (!QFile::rename(tmpPath, destPath)) {
		QFile::remove(tmpPath);
		if (errorOut) *errorOut = QStringLiteral("Не удалось сохранить плагин в папку plugins.");
		return false;
	}

	Settings::Instance().mutableData().enabledPlugins.insert(parsed.id, true);
	Settings::Instance().notifyChanged();
	reload();
	return true;
}

QJsonValue Manager::getPluginSetting(
		const QString &pluginId,
		const QString &key,
		const QJsonValue &fallback) const {
	QFile f(pluginSettingsPath(pluginId));
	if (!f.open(QIODevice::ReadOnly)) {
		return fallback;
	}
	const auto doc = QJsonDocument::fromJson(f.readAll());
	if (!doc.isObject()) {
		return fallback;
	}
	const auto obj = doc.object();
	return obj.contains(key) ? obj.value(key) : fallback;
}

void Manager::setPluginSetting(
		const QString &pluginId,
		const QString &key,
		const QJsonValue &value) {
	QJsonObject obj;
	QFile rf(pluginSettingsPath(pluginId));
	if (rf.open(QIODevice::ReadOnly)) {
		const auto doc = QJsonDocument::fromJson(rf.readAll());
		if (doc.isObject()) {
			obj = doc.object();
		}
		rf.close();
	}
	obj[key] = value;

	QFile wf(pluginSettingsPath(pluginId));
	if (wf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		wf.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
	}
}

void Manager::runPythonSendHook(
		const InstalledPlugin &plugin,
		QString &text,
		OutgoingHookResult &result) const {
	ensurePyHostScript();
	QProcess proc;
	proc.start(
		Settings::Instance().data().pythonExecutable,
		{ pyHostScriptPath() });
	if (!proc.waitForStarted(600)) {
		return;
	}

	QJsonObject settingsObj;
	for (const auto &item : plugin.settingsSchema) {
		if (!item.key.isEmpty()) {
			settingsObj[item.key] = getPluginSetting(plugin.id, item.key, item.defaultValue);
		}
	}

	QJsonObject req;
	req[QStringLiteral("action")] = QStringLiteral("on_send_message");
	req[QStringLiteral("plugin")] = plugin.filePath;
	req[QStringLiteral("text")] = text;
	req[QStringLiteral("settings")] = settingsObj;

	proc.write(QJsonDocument(req).toJson(QJsonDocument::Compact));
	proc.closeWriteChannel();
	if (!proc.waitForFinished(1500)) {
		proc.kill();
		return;
	}

	const auto doc = QJsonDocument::fromJson(proc.readAllStandardOutput());
	if (!doc.isObject() || !doc.object().value(QStringLiteral("ok")).toBool()) {
		return;
	}
	const auto o = doc.object();
	const int strategy = o.value(QStringLiteral("strategy")).toInt(0);
	const QString toast = o.value(QStringLiteral("toast")).toString();
	if (!toast.isEmpty()) {
		result.toastMessage = toast;
	}
	if (strategy == 2) {
		result.allowSend = false;
	} else if (strategy == 1) {
		text = o.value(QStringLiteral("text")).toString(text);
		result.modified = true;
	}
}

OutgoingHookResult Manager::processOutgoingMessage(QString &text) {
	OutgoingHookResult res;
	const QString trimmed = text.trimmed();
	if (trimmed.isEmpty()) {
		return res;
	}

	// Built-in Willwixgram diagnostic slash command.
	if (trimmed == QStringLiteral("/wwg")) {
		res.allowSend = false;
		res.toastMessage = QStringLiteral("Willwixgram v%1 | Активных плагинов: %2")
			.arg(QString::fromLatin1(kWillwixVersion))
			.arg(enabledCount());
		return res;
	}

	const auto resolvePlaceholders = [&](const InstalledPlugin &plugin, QString tmpl, const QString &args) {
		tmpl.replace(QStringLiteral("{args}"), args);
		tmpl.replace(
			QStringLiteral("{time}"),
			QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")));
		tmpl.replace(
			QStringLiteral("{date}"),
			QDateTime::currentDateTime().toString(QStringLiteral("dd.MM.yyyy")));

		static const QRegularExpression settingRe(QStringLiteral("\\{setting:([A-Za-z0-9_\\-]+)\\}"));
		auto it = settingRe.globalMatch(tmpl);
		QList<QPair<QString, QString>> replacements;
		while (it.hasNext()) {
			const auto m = it.next();
			const auto key = m.captured(1);
			QJsonValue fallback;
			for (const auto &s : plugin.settingsSchema) {
				if (s.key == key) {
					fallback = s.defaultValue;
					break;
				}
			}
			const auto val = getPluginSetting(plugin.id, key, fallback);
			replacements.append({ m.captured(0), val.toVariant().toString() });
		}
		for (const auto &pair : replacements) {
			tmpl.replace(pair.first, pair.second);
		}
		return tmpl;
	};

	for (const auto &plugin : _plugins) {
		if (!plugin.enabled) {
			continue;
		}
		if (plugin.format == PluginFormat::PythonExtera) {
			runPythonSendHook(plugin, text, res);
			if (!res.allowSend) {
				return res;
			}
			continue;
		}

		// 1. Slash commands.
		for (const auto &cmd : plugin.commands) {
			if (trimmed == cmd.trigger || trimmed.startsWith(cmd.trigger + QLatin1Char(' '))) {
				QString args = trimmed.mid(cmd.trigger.size()).trimmed();
				if (!cmd.transform.isEmpty()) {
					args = ApplyTransformMode(cmd.transform, args);
				}
				const QString rendered = cmd.templateText.isEmpty()
					? args
					: resolvePlaceholders(plugin, cmd.templateText, args);
				if (cmd.localToastOnly) {
					res.allowSend = false;
					res.toastMessage = rendered;
					return res;
				}
				text = rendered.trimmed();
				res.modified = true;
				break;
			}
		}

		// 2. General outgoing text transforms.
		for (const auto &tr : plugin.transforms) {
			if (!tr.enabledSettingKey.isEmpty()) {
				QJsonValue fallback(false);
				for (const auto &s : plugin.settingsSchema) {
					if (s.key == tr.enabledSettingKey) {
						fallback = s.defaultValue;
						break;
					}
				}
				if (!getPluginSetting(plugin.id, tr.enabledSettingKey, fallback).toBool(false)) {
					continue;
				}
			}
			const QString val = resolvePlaceholders(plugin, tr.value, text);
			if (tr.mode == QStringLiteral("prefix") && !val.isEmpty()) {
				text = val + text;
				res.modified = true;
			} else if (tr.mode == QStringLiteral("suffix") && !val.isEmpty()) {
				text = text + val;
				res.modified = true;
			} else if (tr.mode == QStringLiteral("replace") && !val.isEmpty()) {
				const QString rep = resolvePlaceholders(plugin, tr.replaceWith, text);
				if (text.contains(val)) {
					text.replace(val, rep);
					res.modified = true;
				}
			} else if (tr.mode == QStringLiteral("mock")
				|| tr.mode == QStringLiteral("wide")
				|| tr.mode == QStringLiteral("reverse")
				|| tr.mode == QStringLiteral("upper")
				|| tr.mode == QStringLiteral("clap")) {
				text = ApplyTransformMode(tr.mode, text);
				res.modified = true;
			}
		}
	}

	return res;
}

} // namespace Willwix::Plugins
