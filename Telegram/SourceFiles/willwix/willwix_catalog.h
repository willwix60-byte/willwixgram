/*
This file is part of Willwixgram (fork of Telegram Desktop).
VPS Plugin Catalog HTTP/HTTPS client using Qt6 QNetworkAccessManager.
*/
#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtNetwork/QNetworkAccessManager>

#include <functional>
#include <memory>
#include <vector>

namespace Willwix::Catalog {

struct CatalogEntry {
	QString id;
	QString name;
	QString version;
	QString author;
	QString description;
	QString category;
	QStringList tags;
	QString downloadUrl;
	QString sha256;
	qint64 sizeBytes = 0;
	QString sourceRepo;
};

struct CatalogFetchResult {
	bool ok = false;
	QString repoName;
	QString error;
	std::vector<CatalogEntry> plugins;
};

struct InstallResult {
	bool ok = false;
	QString message;
};

class Client final {
public:
	static Client &Instance();

	void fetchCatalog(std::function<void(CatalogFetchResult)> callback);
	void downloadAndInstall(
		const CatalogEntry &entry,
		std::function<void(InstallResult)> callback);

private:
	Client();

	QNetworkAccessManager _network;
};

} // namespace Willwix::Catalog
