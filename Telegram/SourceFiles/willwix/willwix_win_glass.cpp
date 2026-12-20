/*
This file is part of Willwixgram (fork of Telegram Desktop).
*/
#include "willwix/willwix_win_glass.h"

#include "willwix/willwix_math.h"
#include "willwix/willwix_settings.h"

#include <QtCore/QOperatingSystemVersion>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif // Q_OS_WIN

namespace Willwix::WinGlass {

void ApplyToMainWindow(QWidget *window) {
	if (!window) {
		return;
	}
	const auto &cfg = Settings::Instance().data();

	const double opacity = cfg.liquidGlassEnabled
		? (double(Math::ClampInt(cfg.glassWindowOpacity, 78, 100)) / 100.0)
		: 1.0;
	if (std::abs(window->windowOpacity() - opacity) > 0.005) {
		window->setWindowOpacity(opacity);
	}

#ifdef Q_OS_WIN
	const auto hwnd = reinterpret_cast<HWND>(window->winId());
	if (!hwnd) {
		return;
	}

	const auto os = QOperatingSystemVersion::current();
	const int build = os.microVersion();

	// Windows 11 (22000+): rounded corners & accent border color.
	if (build >= 22000) {
		constexpr DWORD kDwmwaWindowCornerPreference = 33;
		constexpr DWORD kDwmwaBorderColor = 34;
		constexpr DWORD kDwmwcpRound = 2;
		constexpr DWORD kDwmwaColorDefault = 0xFFFFFFFFu;

		DWORD cornerPref = kDwmwcpRound;
		DwmSetWindowAttribute(
			hwnd,
			kDwmwaWindowCornerPreference,
			&cornerPref,
			sizeof(cornerPref));

		DWORD borderColor = kDwmwaColorDefault;
		if (cfg.liquidGlassEnabled) {
			const auto rgb = Math::ParseHexColor(cfg.glassAccentHex.toStdString());
			if (rgb.valid) {
				borderColor = RGB(rgb.r, rgb.g, rgb.b);
			}
		}
		DwmSetWindowAttribute(
			hwnd,
			kDwmwaBorderColor,
			&borderColor,
			sizeof(borderColor));
	}

	// Windows 11 22H2 (22621+): System Backdrop Type (Acrylic / Mica / Tabbed).
	if (build >= 22621) {
		constexpr DWORD kDwmwaSystemBackdropType = 38;
		constexpr DWORD kBackdropAuto = 0;
		constexpr DWORD kBackdropNone = 1;
		constexpr DWORD kBackdropMica = 2;
		constexpr DWORD kBackdropAcrylic = 3;
		constexpr DWORD kBackdropTabbed = 4;

		DWORD backdrop = kBackdropNone;
		if (cfg.liquidGlassEnabled) {
			switch (cfg.dwmBackdrop) {
			case DwmBackdropMode::Auto: backdrop = kBackdropAuto; break;
			case DwmBackdropMode::Acrylic: backdrop = kBackdropAcrylic; break;
			case DwmBackdropMode::Mica: backdrop = kBackdropMica; break;
			case DwmBackdropMode::MicaAlt: backdrop = kBackdropTabbed; break;
			case DwmBackdropMode::None: backdrop = kBackdropNone; break;
			}
		}
		DwmSetWindowAttribute(
			hwnd,
			kDwmwaSystemBackdropType,
			&backdrop,
			sizeof(backdrop));
	}
#endif // Q_OS_WIN
}

} // namespace Willwix::WinGlass
