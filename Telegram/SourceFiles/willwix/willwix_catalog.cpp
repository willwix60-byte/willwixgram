/*
This file is part of Willwixgram (fork of Telegram Desktop).
*/
#include "willwix/willwix_catalog.h"

#include "willwix/willwix_math.h"
#include "willwix/willwix_plugins.h"
#include "willwix/willwix_settings.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QUrl>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

namespace Willwix::Catalog {
namespace {

[[nodiscard]] QNetworkRequest MakeRequest(const QUrl &url) {
	QNetworkRequest req(url);
	req.setHeader(
		QNetworkRequest::UserAgentHeader,
		QStringLiteral("Willwixgram/%1 (Windows x64)").arg(QString::fromLatin1(kWillwixVersion)));
	req.setAttribute(
		QNetworkRequest::RedirectPolicyAttribute,
		QNetworkRequest::NoLessSafeRedirectPolicy);
	req.setTransferTimeout(15000);
	return req;
}

} // namespace

Client::Client() = default;

Client &Client::Instance() {
	static Client inst;
	return inst;
}

void Client::fetchCatalog(std::function<void(CatalogFetchResult)> callback) {
	const QString rawUrl = Settings::Instance().data().catalogUrl.trimmed();
	const QUrl url(rawUrl);
	if (!url.isValid() || (url.scheme() != QStringLiteral("https") && url.scheme() != QStringLiteral("http"))) {
		if (callback) {
			callback({
				.ok = false,
				.error = QStringLiteral("Некорректный URL каталога: %1").arg(rawUrl),
			});
		}
		return;
	}

	auto *reply = _network.get(MakeRequest(url));
	QObject::connect(reply, &QNetworkReply::finished, [reply, url, rawUrl, callback = std::move(callback)]() {
		CatalogFetchResult res;
		res.repoName = rawUrl;
		if (reply->error() != QNetworkReply::NoError) {
			res.error = QStringLiteral("Ошибка подключения к %1: %2")
				.arg(rawUrl, reply->errorString());
			reply->deleteLater();
			if (callback) callback(std::move(res));
			return;
		}

		const QByteArray payload = reply->readAll();
		reply->deleteLater();

		QJsonParseError err;
		const auto doc = QJsonDocument::fromJson(payload, &err);
		if (err.error != QJsonParseError::NoError || !doc.isObject()) {
			res.error = QStringLiteral("Ответ сервера не является корректным JSON каталога.");
			if (callback) callback(std::move(res));
			return;
		}

		const auto root = doc.object();
		res.repoName = root.value(QStringLiteral("name")).toString(rawUrl);
		const auto arr = root.value(QStringLiteral("plugins")).toArray();

		for (const auto &val : arr) {
			if (!val.isObject()) continue;
			const auto o = val.toObject();
			const auto id = o.value(QStringLiteral("id")).toString().trimmed().toLower();
			const auto name = o.value(QStringLiteral("name")).toString().trimmed();
			const auto dlRaw = o.value(QStringLiteral("downloadUrl")).toString().trimmed();
			if (!Math::IsValidPluginId(id.toStdString()) || name.isEmpty() || dlRaw.isEmpty()) {
				continue;
			}

			const QUrl resolved = url.resolved(QUrl(dlRaw));
			if (!resolved.isValid()
				|| (resolved.scheme() != QStringLiteral("https") && resolved.scheme() != QStringLiteral("http"))) {
				continue;
			}

			CatalogEntry entry;
			entry.id = id;
			entry.name = name;
			entry.version = o.value(QStringLiteral("version")).toString(QStringLiteral("1.0.0"));
			entry.author = o.value(QStringLiteral("author")).toString(QStringLiteral("Unknown"));
			entry.description = o.value(QStringLiteral("description")).toString();
			entry.category = o.value(QStringLiteral("category")).toString(QStringLiteral("utility"));
			for (const auto &t : o.value(QStringLiteral("tags")).toArray()) {
				if (t.isString()) entry.tags.append(t.toString());
			}
			entry.downloadUrl = resolved.toString();
			const auto sha = o.value(QStringLiteral("sha256")).toString().trimmed().toLower();
			if (Math::IsValidSha256Hex(sha.toStdString())) {
				entry.sha256 = sha;
			}
			entry.sizeBytes = o.value(QStringLiteral("sizeBytes")).toInteger(0);
			entry.sourceRepo = res.repoName;
			res.plugins.push_back(std::move(entry));
		}

		res.ok = true;
		if (callback) callback(std::move(res));
	});
}

void Client::downloadAndInstall(
		const CatalogEntry &entry,
		std::function<void(InstallResult)> callback) {
	const QUrl url(entry.downloadUrl);
	if (!url.isValid()) {
		if (callback) {
			callback({ false, QStringLiteral("Некорректная ссылка загрузки плагина.") });
		}
		return;
	}

	auto *reply = _network.get(MakeRequest(url));
	QObject::connect(reply, &QNetworkReply::finished, [reply, entry, url, callback = std::move(callback)]() {
		if (reply->error() != QNetworkReply::NoError) {
			const auto errStr = reply->errorString();
			reply->deleteLater();
			if (callback) {
				callback({ false, QStringLiteral("Ошибка скачивания: %1").arg(errStr) });
			}
			return;
		}
		const QByteArray bytes = reply->readAll();
		reply->deleteLater();

		QString filename = url.fileName();
		if (filename.isEmpty()) {
			filename = entry.id + QStringLiteral(".wwgplugin");
		}

		QString installErr;
		const bool ok = Plugins::Manager::Instance().installPluginBytes(
			filename,
			bytes,
			entry.sha256,
			&installErr);
		if (callback) {
			callback({
				ok,
				ok
					? QStringLiteral("Плагин «%1» v%2 установлен!").arg(entry.name, entry.version)
					: installErr,
			});
		}
	});
}

} // namespace Willwix::Catalog
