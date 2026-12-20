/*
This file is part of Willwixgram (fork of Telegram Desktop).
*/
#include "settings/sections/settings_willwix.h"

#include "core/file_utilities.h"
#include "lang/lang_keys.h"
#include "settings/settings_common.h"
#include "settings/settings_common_session.h"
#include "ui/boxes/confirm_box.h"
#include "ui/boxes/single_choice_box.h"
#include "ui/layers/generic_box.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/continuous_sliders.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/vertical_list.h"
#include "willwix/willwix_catalog.h"
#include "willwix/willwix_math.h"
#include "willwix/willwix_plugins.h"
#include "willwix/willwix_settings.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <QtCore/QFileInfo>
#include <QtCore/QPointer>

#include <cmath>
#include <vector>

namespace Settings {
namespace {

void AddIntSlider(
		not_null<Ui::VerticalLayout*> container,
		const QString &title,
		int minVal,
		int maxVal,
		int currentVal,
		const QString &unit,
		Fn<void(int)> onChanged) {
	Ui::AddSubsectionTitle(container, rpl::single(title));

	auto sliderWithLabel = MakeSliderWithLabel(
		container,
		st::settingsScale,
		st::settingsScaleLabel,
		st::normalFont->spacew * 2,
		st::settingsScaleLabel.style.font->width(QStringLiteral("250%")),
		true);
	const auto slider = sliderWithLabel.slider;
	const auto label = sliderWithLabel.label;
	container->add(
		std::move(sliderWithLabel.widget),
		st::settingsScalePadding);

	const int span = std::max(1, maxVal - minVal);
	const int clamped = Willwix::Math::ClampInt(currentVal, minVal, maxVal);
	const auto updateLabel = [label, unit](int v) {
		label->setText(QString::number(v) + unit);
	};
	updateLabel(clamped);
	slider->setValue(double(clamped - minVal) / double(span));

	const auto apply = [=](float64 raw) {
		const int val = Willwix::Math::ClampInt(
			minVal + int(std::lround(raw * double(span))),
			minVal,
			maxVal);
		updateLabel(val);
		onChanged(val);
	};
	slider->setChangeProgressCallback([=](float64 raw) {
		const int val = Willwix::Math::ClampInt(
			minVal + int(std::lround(raw * double(span))),
			minVal,
			maxVal);
		updateLabel(val);
	});
	slider->setChangeFinishedCallback(apply);
}

void ShowTextInputBox(
		not_null<Window::SessionController*> controller,
		const QString &title,
		const QString &placeholder,
		const QString &initial,
		Fn<void(QString)> onSave) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(title));
		const auto field = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			Ui::InputField::Mode::NoNewlines,
			rpl::single(placeholder),
			initial));
		const auto submit = [=] {
			const auto val = field->getLastText().trimmed();
			onSave(val);
			box->closeBox();
		};
		field->submits() | rpl::on_next(submit, field->lifetime());
		box->addButton(tr::lng_settings_save(), submit);
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
		box->setFocusCallback([=] { field->setFocusFast(); });
	}));
}

void ShowPluginSettingsBox(
		not_null<Window::SessionController*> controller,
		const Willwix::Plugins::InstalledPlugin &plugin,
		Fn<void()> onListMutated) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(
			QStringLiteral("%1 v%2").arg(plugin.name, plugin.version)));

		const auto content = box->verticalLayout();
		if (!plugin.description.isEmpty()) {
			content->add(
				object_ptr<Ui::FlatLabel>(
					content,
					rpl::single(
						QStringLiteral("%1\nАвтор: %2 | Формат: %3")
							.arg(
								plugin.description,
								plugin.author,
								plugin.format == Willwix::Plugins::PluginFormat::PythonExtera
									? QStringLiteral("Python (.plugin)")
									: QStringLiteral("Native (.wwgplugin)"))),
					st::boxLabel),
				st::boxPadding);
		}

		if (plugin.settingsSchema.empty()) {
			Ui::AddDividerText(
				content,
				rpl::single(QStringLiteral("У этого плагина нет дополнительных параметров.")));
		} else {
			for (const auto &item : plugin.settingsSchema) {
				using ST = Willwix::Plugins::SettingType;
				switch (item.type) {
				case ST::Header:
					Ui::AddSubsectionTitle(content, rpl::single(item.label));
					break;
				case ST::Divider:
					Ui::AddDivider(content);
					break;
				case ST::Text:
					Ui::AddDividerText(content, rpl::single(item.label));
					break;
				case ST::Switch: {
					const bool cur = Willwix::Plugins::Manager::Instance()
						.getPluginSetting(plugin.id, item.key, item.defaultValue)
						.toBool(item.defaultValue.toBool(false));
					const auto btn = AddButtonWithIcon(
						content,
						rpl::single(item.label),
						st::settingsButtonNoIcon);
					btn->toggleOn(rpl::single(cur));
					btn->toggledChanges() | rpl::on_next([pid = plugin.id, key = item.key](bool v) {
						Willwix::Plugins::Manager::Instance().setPluginSetting(pid, key, v);
					}, btn->lifetime());
					if (!item.description.isEmpty()) {
						Ui::AddDividerText(content, rpl::single(item.description));
					}
					break;
				}
				case ST::Slider: {
					const int cur = Willwix::Plugins::Manager::Instance()
						.getPluginSetting(plugin.id, item.key, item.defaultValue)
						.toInt(item.defaultValue.toInt(item.min));
					AddIntSlider(
						content,
						item.label,
						item.min,
						item.max,
						cur,
						item.unit,
						[pid = plugin.id, key = item.key](int v) {
							Willwix::Plugins::Manager::Instance().setPluginSetting(pid, key, v);
						});
					break;
				}
				case ST::Input: {
					const QString cur = Willwix::Plugins::Manager::Instance()
						.getPluginSetting(plugin.id, item.key, item.defaultValue)
						.toString(item.defaultValue.toString());
					const auto field = content->add(
						object_ptr<Ui::InputField>(
							content,
							st::defaultInputField,
							Ui::InputField::Mode::NoNewlines,
							rpl::single(item.label),
							cur),
						st::boxRowPadding);
					field->changes() | rpl::on_next([pid = plugin.id, key = item.key, field] {
						Willwix::Plugins::Manager::Instance().setPluginSetting(
							pid,
							key,
							field->getLastText());
					}, field->lifetime());
					break;
				}
				}
			}
		}

		Ui::AddSkip(content);
		const auto delBtn = AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Удалить плагин")),
			st::settingsButton,
			{ &st::menuIconDelete });
		delBtn->addClickHandler([=] {
			QString err;
			if (Willwix::Plugins::Manager::Instance().uninstallPlugin(plugin.id, &err)) {
				box->closeBox();
				controller->showToast(QStringLiteral("Плагин «%1» удалён.").arg(plugin.name));
				if (onListMutated) onListMutated();
			} else {
				controller->showToast(err);
			}
		});

		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}));
}

// ---------------------------------------------------------------------------
// 1. Main Willwixgram Section
// ---------------------------------------------------------------------------
class WillwixMain final : public Section<WillwixMain> {
public:
	WillwixMain(QWidget *parent, not_null<Window::SessionController*> controller)
	: Section(parent, controller) {
		setupContent();
	}

	[[nodiscard]] rpl::producer<QString> title() override {
		return rpl::single(QStringLiteral("Willwixgram"));
	}

private:
	void setupContent() {
		const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
		auto &ws = Willwix::Settings::Instance();
		const auto &cfg = ws.data();

		Ui::AddSkip(content);
		Ui::AddSubsectionTitle(
			content,
			rpl::single(QStringLiteral("Willwixgram v%1 — Быстрые переключатели")
				.arg(QString::fromLatin1(Willwix::kWillwixVersion))));

		{
			const auto btn = AddButtonWithIcon(
				content,
				rpl::single(QStringLiteral("Liquid Glass (стекло и DWM Acrylic)")),
				st::settingsButton,
				{ &st::menuIconPalette });
			btn->toggleOn(rpl::single(cfg.liquidGlassEnabled));
			btn->toggledChanges() | rpl::on_next([](bool v) {
				Willwix::Settings::Instance().mutableData().liquidGlassEnabled = v;
				Willwix::Settings::Instance().notifyChanged(true, false, false, false);
			}, btn->lifetime());
		}
		{
			const auto btn = AddButtonWithIcon(
				content,
				rpl::single(QStringLiteral("Живые обои (шейдеры / GIF / WebP)")),
				st::settingsButton,
				{ &st::menuIconPhoto });
			btn->toggleOn(rpl::single(cfg.liveWallpaperEnabled));
			btn->toggledChanges() | rpl::on_next([](bool v) {
				Willwix::Settings::Instance().mutableData().liveWallpaperEnabled = v;
				Willwix::Settings::Instance().notifyChanged(false, true, false, false);
			}, btn->lifetime());
		}
		{
			const auto btn = AddButtonWithIcon(
				content,
				rpl::single(QStringLiteral("Кастомные анимации и физика кривых")),
				st::settingsButton,
				{ &st::menuIconPowerUsage });
			btn->toggleOn(rpl::single(cfg.animationsCustomEnabled));
			btn->toggledChanges() | rpl::on_next([](bool v) {
				Willwix::Settings::Instance().mutableData().animationsCustomEnabled = v;
				Willwix::Settings::Instance().notifyChanged(false, false, true, false);
			}, btn->lifetime());
		}
		{
			const auto btn = AddButtonWithIcon(
				content,
				rpl::single(QStringLiteral("Motion Blur при прокрутке чатов")),
				st::settingsButton,
				{ &st::menuIconExperimental });
			btn->toggleOn(rpl::single(cfg.motionBlurEnabled));
			btn->toggledChanges() | rpl::on_next([](bool v) {
				Willwix::Settings::Instance().mutableData().motionBlurEnabled = v;
				Willwix::Settings::Instance().notifyChanged(false, false, false, true);
			}, btn->lifetime());
		}

		Ui::AddSkip(content);
		Ui::AddDivider(content);
		Ui::AddSkip(content);
		Ui::AddSubsectionTitle(content, rpl::single(QStringLiteral("Разделы Willwixgram")));

		AddButtonWithLabel(
			content,
			rpl::single(QStringLiteral("Liquid Glass и оформление")),
			rpl::single(Willwix::GlassPresetName(cfg.glassPreset)),
			st::settingsButton,
			{ &st::menuIconChangeColors }
		)->addClickHandler([=] { showOther(WillwixGlassId()); });

		AddButtonWithLabel(
			content,
			rpl::single(QStringLiteral("Живые обои")),
			rpl::single(cfg.wallpaperMode == Willwix::WallpaperMode::Shader
				? Willwix::ShaderPresetName(cfg.shaderPreset)
				: QStringLiteral("Свой файл")),
			st::settingsButton,
			{ &st::menuIconPhoto }
		)->addClickHandler([=] { showOther(WillwixWallpaperId()); });

		AddButtonWithLabel(
			content,
			rpl::single(QStringLiteral("Анимации и Motion Blur")),
			rpl::single(QStringLiteral("%1% • %2")
				.arg(cfg.animationSpeedPercent)
				.arg(Willwix::EasingPresetName(cfg.easingPreset))),
			st::settingsButton,
			{ &st::menuIconPowerUsage }
		)->addClickHandler([=] { showOther(WillwixAnimationsId()); });

		AddButtonWithLabel(
			content,
			rpl::single(QStringLiteral("Плагины (exteraGram-формат)")),
			rpl::single(QString::number(Willwix::Plugins::Manager::Instance().enabledCount())),
			st::settingsButton,
			{ &st::menuIconManage }
		)->addClickHandler([=] { showOther(WillwixPluginsId()); });

		AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Каталог плагинов (VPS)")),
			st::settingsButton,
			{ &st::menuIconDownload }
		)->addClickHandler([=] { showOther(WillwixCatalogId()); });

		Ui::AddSkip(content);
		Ui::AddDivider(content);
		Ui::AddSkip(content);
		Ui::AddSubsectionTitle(content, rpl::single(QStringLiteral("Конфигурация")));

		AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Экспортировать настройки (JSON)")),
			st::settingsButton,
			{ &st::menuIconExport }
		)->addClickHandler([=] {
			FileDialog::GetWritePath(
				this,
				QStringLiteral("Экспорт настроек Willwixgram"),
				QStringLiteral("JSON (*.json)"),
				QStringLiteral("willwixgram-config.json"),
				crl::guard(this, [ctrl = controller()](QString path) {
					if (Willwix::Settings::Instance().exportToFile(path)) {
						ctrl->showToast(QStringLiteral("Настройки сохранены."));
					} else {
						ctrl->showToast(QStringLiteral("Ошибка сохранения файла."));
					}
				}));
		});

		AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Импортировать настройки (JSON)")),
			st::settingsButton,
			{ &st::menuIconShowInFolder }
		)->addClickHandler([=] {
			FileDialog::GetOpenPath(
				this,
				QStringLiteral("Импорт настроек Willwixgram"),
				QStringLiteral("JSON (*.json)"),
				crl::guard(this, [ctrl = controller()](FileDialog::OpenResult res) {
					if (!res.paths.isEmpty()
						&& Willwix::Settings::Instance().importFromFile(res.paths.front())) {
						ctrl->showToast(QStringLiteral("Настройки Willwixgram импортированы."));
					}
				}));
		});

		AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Сбросить настройки Willwixgram")),
			st::settingsButton,
			{ &st::menuIconDelete }
		)->addClickHandler([=] {
			controller()->show(Ui::MakeConfirmBox({
				.text = rpl::single(QStringLiteral("Сбросить все настройки Liquid Glass, обоев, анимаций и Motion Blur на стандартные?")),
				.confirmed = [ctrl = controller()](Fn<void()> close) {
					Willwix::Settings::Instance().resetToDefaults();
					close();
					ctrl->showToast(QStringLiteral("Настройки сброшены."));
				},
			}));
		});

		Ui::AddSkip(content);
		Ui::AddDividerText(
			content,
			rpl::single(QStringLiteral("Willwixgram v%1 • Форк Telegram Desktop с поддержкой Liquid Glass, живых обоев, Motion Blur и каталога плагинов.")
				.arg(QString::fromLatin1(Willwix::kWillwixVersion))));

		Ui::ResizeFitChild(this, content);
	}
};

// ---------------------------------------------------------------------------
// 2. Liquid Glass Section
// ---------------------------------------------------------------------------
class WillwixGlass final : public Section<WillwixGlass> {
public:
	WillwixGlass(QWidget *parent, not_null<Window::SessionController*> controller)
	: Section(parent, controller) {
		setupContent();
	}

	[[nodiscard]] rpl::producer<QString> title() override {
		return rpl::single(QStringLiteral("Liquid Glass"));
	}

private:
	void setupContent() {
		const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
		const auto &cfg = Willwix::Settings::Instance().data();

		Ui::AddSkip(content);
		Ui::AddSubsectionTitle(content, rpl::single(QStringLiteral("Стекло и системный фон Windows 11")));

		const auto presetLabel = content->lifetime().make_state<rpl::variable<QString>>(
			Willwix::GlassPresetName(cfg.glassPreset));
		AddButtonWithLabel(
			content,
			rpl::single(QStringLiteral("Пресет Liquid Glass")),
			presetLabel->value(),
			st::settingsButton,
			{ &st::menuIconPalette }
		)->addClickHandler([=] {
			const auto options = std::vector<QString>{
				Willwix::GlassPresetName(Willwix::GlassPreset::LiquidClear),
				Willwix::GlassPresetName(Willwix::GlassPreset::FrostedObsidian),
				Willwix::GlassPresetName(Willwix::GlassPreset::AppleFrost),
				Willwix::GlassPresetName(Willwix::GlassPreset::NeonCyber),
				Willwix::GlassPresetName(Willwix::GlassPreset::Minimal),
			};
			const int current = std::clamp(
				int(Willwix::Settings::Instance().data().glassPreset),
				0,
				int(options.size()) - 1);
			controller()->show(Box([=](not_null<Ui::GenericBox*> box) {
				SingleChoiceBox(box, {
					.title = rpl::single(QStringLiteral("Выбор пресета Liquid Glass")),
					.options = options,
					.initialSelection = current,
					.callback = [=](int index) {
						const auto p = Willwix::GlassPreset(index);
						Willwix::Settings::Instance().applyGlassPreset(p);
						*presetLabel = Willwix::GlassPresetName(p);
					},
				});
			}));
		});

		const auto dwmLabel = content->lifetime().make_state<rpl::variable<QString>>(
			Willwix::DwmBackdropName(cfg.dwmBackdrop));
		AddButtonWithLabel(
			content,
			rpl::single(QStringLiteral("Системный слой Windows DWM")),
			dwmLabel->value(),
			st::settingsButton,
			{ &st::menuIconChangeColors }
		)->addClickHandler([=] {
			const auto options = std::vector<QString>{
				Willwix::DwmBackdropName(Willwix::DwmBackdropMode::Auto),
				Willwix::DwmBackdropName(Willwix::DwmBackdropMode::Acrylic),
				Willwix::DwmBackdropName(Willwix::DwmBackdropMode::Mica),
				Willwix::DwmBackdropName(Willwix::DwmBackdropMode::MicaAlt),
				Willwix::DwmBackdropName(Willwix::DwmBackdropMode::None),
			};
			const int current = int(Willwix::Settings::Instance().data().dwmBackdrop);
			controller()->show(Box([=](not_null<Ui::GenericBox*> box) {
				SingleChoiceBox(box, {
					.title = rpl::single(QStringLiteral("Системный фон окна (DWM)")),
					.options = options,
					.initialSelection = current,
					.callback = [=](int index) {
						const auto mode = Willwix::DwmBackdropMode(index);
						Willwix::Settings::Instance().mutableData().dwmBackdrop = mode;
						Willwix::Settings::Instance().mutableData().glassPreset = Willwix::GlassPreset::Custom;
						Willwix::Settings::Instance().notifyChanged(true, false, false, false);
						*dwmLabel = Willwix::DwmBackdropName(mode);
					},
				});
			}));
		});

		const auto chromBtn = AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Хроматическая кромка (RGB Prism Edge)")),
			st::settingsButton,
			{ &st::menuIconExperimental });
		chromBtn->toggleOn(rpl::single(cfg.glassChromaticEdge));
		chromBtn->toggledChanges() | rpl::on_next([](bool v) {
			Willwix::Settings::Instance().mutableData().glassChromaticEdge = v;
			Willwix::Settings::Instance().notifyChanged(true, false, false, false);
		}, chromBtn->lifetime());

		Ui::AddSkip(content);
		Ui::AddDivider(content);
		Ui::AddSkip(content);

		AddIntSlider(
			content,
			QStringLiteral("Размытие стекла (Blur Radius)"),
			0,
			48,
			cfg.glassBlurRadius,
			QStringLiteral(" px"),
			[](int v) {
				Willwix::Settings::Instance().mutableData().glassBlurRadius = v;
				Willwix::Settings::Instance().notifyChanged(true, false, false, false);
			});

		AddIntSlider(
			content,
			QStringLiteral("Рефракция и блики (Refraction)"),
			0,
			100,
			cfg.glassRefraction,
			QStringLiteral("%"),
			[](int v) {
				Willwix::Settings::Instance().mutableData().glassRefraction = v;
				Willwix::Settings::Instance().notifyChanged(true, false, false, false);
			});

		AddIntSlider(
			content,
			QStringLiteral("Плотность стекла (Opacity)"),
			10,
			95,
			cfg.glassOpacity,
			QStringLiteral("%"),
			[](int v) {
				Willwix::Settings::Instance().mutableData().glassOpacity = v;
				Willwix::Settings::Instance().notifyChanged(true, false, false, false);
			});

		AddIntSlider(
			content,
			QStringLiteral("Сила блика грани (Specular Rim)"),
			0,
			100,
			cfg.glassSpecular,
			QStringLiteral("%"),
			[](int v) {
				Willwix::Settings::Instance().mutableData().glassSpecular = v;
				Willwix::Settings::Instance().notifyChanged(true, false, false, false);
			});

		AddIntSlider(
			content,
			QStringLiteral("Прозрачность окна (Window Opacity)"),
			78,
			100,
			cfg.glassWindowOpacity,
			QStringLiteral("%"),
			[](int v) {
				Willwix::Settings::Instance().mutableData().glassWindowOpacity = v;
				Willwix::Settings::Instance().notifyChanged(true, false, false, false);
			});

		Ui::AddSkip(content);
		Ui::AddDivider(content);
		Ui::AddSkip(content);

		const auto accentLabel = content->lifetime().make_state<rpl::variable<QString>>(cfg.glassAccentHex);
		AddButtonWithLabel(
			content,
			rpl::single(QStringLiteral("Акцентный цвет стекла (HEX)")),
			accentLabel->value(),
			st::settingsButton,
			{ &st::menuIconEdit }
		)->addClickHandler([=] {
			ShowTextInputBox(
				controller(),
				QStringLiteral("Акцентный цвет Liquid Glass"),
				QStringLiteral("#56c2ff"),
				Willwix::Settings::Instance().data().glassAccentHex,
				[=](QString hex) {
					if (Willwix::Math::ParseHexColor(hex.toStdString()).valid) {
						Willwix::Settings::Instance().mutableData().glassAccentHex = hex;
						Willwix::Settings::Instance().notifyChanged(true, true, false, false);
						*accentLabel = hex;
					} else {
						controller()->showToast(QStringLiteral("Нужен HEX-формат вроде #56c2ff"));
					}
				});
		});

		const auto tintLabel = content->lifetime().make_state<rpl::variable<QString>>(cfg.glassTintHex);
		AddButtonWithLabel(
			content,
			rpl::single(QStringLiteral("Цвет тонировки стекла (HEX)")),
			tintLabel->value(),
			st::settingsButton,
			{ &st::menuIconEdit }
		)->addClickHandler([=] {
			ShowTextInputBox(
				controller(),
				QStringLiteral("Цвет тонировки Liquid Glass"),
				QStringLiteral("#0c1322"),
				Willwix::Settings::Instance().data().glassTintHex,
				[=](QString hex) {
					if (Willwix::Math::ParseHexColor(hex.toStdString()).valid) {
						Willwix::Settings::Instance().mutableData().glassTintHex = hex;
						Willwix::Settings::Instance().notifyChanged(true, true, false, false);
						*tintLabel = hex;
					} else {
						controller()->showToast(QStringLiteral("Нужен HEX-формат вроде #0c1322"));
					}
				});
		});

		Ui::AddSkip(content);
		Ui::ResizeFitChild(this, content);
	}
};

// ---------------------------------------------------------------------------
// 3. Live Wallpaper Section
// ---------------------------------------------------------------------------
class WillwixWallpaper final : public Section<WillwixWallpaper> {
public:
	WillwixWallpaper(QWidget *parent, not_null<Window::SessionController*> controller)
	: Section(parent, controller) {
		setupContent();
	}

	[[nodiscard]] rpl::producer<QString> title() override {
		return rpl::single(QStringLiteral("Живые обои"));
	}

private:
	void setupContent() {
		const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
		const auto &cfg = Willwix::Settings::Instance().data();

		Ui::AddSkip(content);
		const auto enBtn = AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Включить живые обои в чатах")),
			st::settingsButton,
			{ &st::menuIconPhoto });
		enBtn->toggleOn(rpl::single(cfg.liveWallpaperEnabled));
		enBtn->toggledChanges() | rpl::on_next([](bool v) {
			Willwix::Settings::Instance().mutableData().liveWallpaperEnabled = v;
			Willwix::Settings::Instance().notifyChanged(false, true, false, false);
		}, enBtn->lifetime());

		const auto modeLabel = content->lifetime().make_state<rpl::variable<QString>>(
			cfg.wallpaperMode == Willwix::WallpaperMode::Shader
				? QStringLiteral("Процедурный шейдер")
				: QStringLiteral("Свой файл (GIF / WebP / PNG)"));
		AddButtonWithLabel(
			content,
			rpl::single(QStringLiteral("Режим обоев")),
			modeLabel->value(),
			st::settingsButton,
			{ &st::menuIconSettings }
		)->addClickHandler([=] {
			const auto options = std::vector<QString>{
				QStringLiteral("Процедурный шейдер (встроенные)"),
				QStringLiteral("Свой файл (GIF / WebP / PNG / JPG)"),
			};
			controller()->show(Box([=](not_null<Ui::GenericBox*> box) {
				SingleChoiceBox(box, {
					.title = rpl::single(QStringLiteral("Источник живых обоев")),
					.options = options,
					.initialSelection = int(Willwix::Settings::Instance().data().wallpaperMode),
					.callback = [=](int idx) {
						Willwix::Settings::Instance().mutableData().wallpaperMode = Willwix::WallpaperMode(idx);
						Willwix::Settings::Instance().notifyChanged(false, true, false, false);
						*modeLabel = (idx == 0)
							? QStringLiteral("Процедурный шейдер")
							: QStringLiteral("Свой файл (GIF / WebP / PNG)");
					},
				});
			}));
		});

		const auto shaderLabel = content->lifetime().make_state<rpl::variable<QString>>(
			Willwix::ShaderPresetName(cfg.shaderPreset));
		AddButtonWithLabel(
			content,
			rpl::single(QStringLiteral("Шейдер живых обоев")),
			shaderLabel->value(),
			st::settingsButton,
			{ &st::menuIconPalette }
		)->addClickHandler([=] {
			const auto options = std::vector<QString>{
				Willwix::ShaderPresetName(Willwix::ShaderPreset::AuroraLiquid),
				Willwix::ShaderPresetName(Willwix::ShaderPreset::ObsidianPlasma),
				Willwix::ShaderPresetName(Willwix::ShaderPreset::CyberNebula),
				Willwix::ShaderPresetName(Willwix::ShaderPreset::LiquidPrism),
				Willwix::ShaderPresetName(Willwix::ShaderPreset::MatrixHorizon),
			};
			controller()->show(Box([=](not_null<Ui::GenericBox*> box) {
				SingleChoiceBox(box, {
					.title = rpl::single(QStringLiteral("Выбор шейдера обоев")),
					.options = options,
					.initialSelection = int(Willwix::Settings::Instance().data().shaderPreset),
					.callback = [=](int idx) {
						const auto preset = Willwix::ShaderPreset(idx);
						Willwix::Settings::Instance().mutableData().shaderPreset = preset;
						Willwix::Settings::Instance().mutableData().wallpaperMode = Willwix::WallpaperMode::Shader;
						Willwix::Settings::Instance().notifyChanged(false, true, false, false);
						*shaderLabel = Willwix::ShaderPresetName(preset);
						*modeLabel = QStringLiteral("Процедурный шейдер");
					},
				});
			}));
		});

		const auto fileLabel = content->lifetime().make_state<rpl::variable<QString>>(
			cfg.customWallpaperPath.isEmpty()
				? QStringLiteral("Не выбран")
				: QFileInfo(cfg.customWallpaperPath).fileName());
		AddButtonWithLabel(
			content,
			rpl::single(QStringLiteral("Выбрать файл (GIF / WebP / PNG / JPG)")),
			fileLabel->value(),
			st::settingsButton,
			{ &st::menuIconShowInFolder }
		)->addClickHandler([=] {
			FileDialog::GetOpenPath(
				this,
				QStringLiteral("Выбор живых обоев"),
				QStringLiteral("Animated & Images (*.gif *.webp *.png *.jpg *.jpeg)"),
				crl::guard(this, [=](FileDialog::OpenResult res) {
					if (!res.paths.isEmpty()) {
						const auto path = res.paths.front();
						Willwix::Settings::Instance().mutableData().customWallpaperPath = path;
						Willwix::Settings::Instance().mutableData().wallpaperMode = Willwix::WallpaperMode::File;
						Willwix::Settings::Instance().notifyChanged(false, true, false, false);
						*fileLabel = QFileInfo(path).fileName();
						*modeLabel = QStringLiteral("Свой файл (GIF / WebP / PNG)");
					}
				}));
		});

		const auto parallaxBtn = AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Параллакс от движения мыши")),
			st::settingsButton,
			{ &st::menuIconExperimental });
		parallaxBtn->toggleOn(rpl::single(cfg.wallpaperParallax));
		parallaxBtn->toggledChanges() | rpl::on_next([](bool v) {
			Willwix::Settings::Instance().mutableData().wallpaperParallax = v;
			Willwix::Settings::Instance().notifyChanged(false, true, false, false);
		}, parallaxBtn->lifetime());

		Ui::AddSkip(content);
		Ui::AddDivider(content);
		Ui::AddSkip(content);

		AddIntSlider(
			content,
			QStringLiteral("Скорость анимации обоев"),
			10,
			250,
			cfg.wallpaperSpeed,
			QStringLiteral("%"),
			[](int v) {
				Willwix::Settings::Instance().mutableData().wallpaperSpeed = v;
				Willwix::Settings::Instance().notifyChanged(false, true, false, false);
			});

		AddIntSlider(
			content,
			QStringLiteral("Яркость обоев"),
			20,
			150,
			cfg.wallpaperBrightness,
			QStringLiteral("%"),
			[](int v) {
				Willwix::Settings::Instance().mutableData().wallpaperBrightness = v;
				Willwix::Settings::Instance().notifyChanged(false, true, false, false);
			});

		AddIntSlider(
			content,
			QStringLiteral("Мягкое размытие обоев"),
			0,
			24,
			cfg.wallpaperBlur,
			QStringLiteral(" px"),
			[](int v) {
				Willwix::Settings::Instance().mutableData().wallpaperBlur = v;
				Willwix::Settings::Instance().notifyChanged(false, true, false, false);
			});

		AddIntSlider(
			content,
			QStringLiteral("Частота кадров обоев (FPS)"),
			15,
			60,
			cfg.wallpaperFps,
			QStringLiteral(" fps"),
			[](int v) {
				Willwix::Settings::Instance().mutableData().wallpaperFps = v;
				Willwix::Settings::Instance().notifyChanged(false, true, false, false);
			});

		Ui::AddSkip(content);
		Ui::ResizeFitChild(this, content);
	}
};

// ---------------------------------------------------------------------------
// 4. Animations & Motion Blur Section
// ---------------------------------------------------------------------------
class WillwixAnimations final : public Section<WillwixAnimations> {
public:
	WillwixAnimations(QWidget *parent, not_null<Window::SessionController*> controller)
	: Section(parent, controller) {
		setupContent();
	}

	[[nodiscard]] rpl::producer<QString> title() override {
		return rpl::single(QStringLiteral("Анимации и Motion Blur"));
	}

private:
	void setupContent() {
		const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
		const auto &cfg = Willwix::Settings::Instance().data();

		Ui::AddSkip(content);
		Ui::AddSubsectionTitle(content, rpl::single(QStringLiteral("Движок анимаций Telegram")));

		const auto customBtn = AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Кастомные кривые и скорость")),
			st::settingsButton,
			{ &st::menuIconPowerUsage });
		customBtn->toggleOn(rpl::single(cfg.animationsCustomEnabled));
		customBtn->toggledChanges() | rpl::on_next([](bool v) {
			Willwix::Settings::Instance().mutableData().animationsCustomEnabled = v;
			Willwix::Settings::Instance().notifyChanged(false, false, true, false);
		}, customBtn->lifetime());

		const auto disBtn = AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Отключить все анимации (мгновенный UI)")),
			st::settingsButton,
			{ &st::menuIconShortcut });
		disBtn->toggleOn(rpl::single(cfg.disableAllAnimations));
		disBtn->toggledChanges() | rpl::on_next([](bool v) {
			Willwix::Settings::Instance().mutableData().disableAllAnimations = v;
			Willwix::Settings::Instance().notifyChanged(false, false, true, false);
		}, disBtn->lifetime());

		const auto easingLabel = content->lifetime().make_state<rpl::variable<QString>>(
			Willwix::EasingPresetName(cfg.easingPreset));
		AddButtonWithLabel(
			content,
			rpl::single(QStringLiteral("Кривая анимации (Easing / Spring)")),
			easingLabel->value(),
			st::settingsButton,
			{ &st::menuIconChangeColors }
		)->addClickHandler([=] {
			const auto options = std::vector<QString>{
				Willwix::EasingPresetName(Willwix::EasingPreset::Default),
				Willwix::EasingPresetName(Willwix::EasingPreset::AppleSpring),
				Willwix::EasingPresetName(Willwix::EasingPreset::FluidSilk),
				Willwix::EasingPresetName(Willwix::EasingPreset::SnappyPro),
				Willwix::EasingPresetName(Willwix::EasingPreset::Bouncy),
				Willwix::EasingPresetName(Willwix::EasingPreset::Linear),
				Willwix::EasingPresetName(Willwix::EasingPreset::CustomBezier),
			};
			controller()->show(Box([=](not_null<Ui::GenericBox*> box) {
				SingleChoiceBox(box, {
					.title = rpl::single(QStringLiteral("Профиль кривой анимаций")),
					.options = options,
					.initialSelection = int(Willwix::Settings::Instance().data().easingPreset),
					.callback = [=](int idx) {
						const auto preset = Willwix::EasingPreset(idx);
						Willwix::Settings::Instance().mutableData().easingPreset = preset;
						Willwix::Settings::Instance().notifyChanged(false, false, true, false);
						*easingLabel = Willwix::EasingPresetName(preset);
					},
				});
			}));
		});

		AddIntSlider(
			content,
			QStringLiteral("Скорость анимаций (100% = стандарт, 200% = 2x быстрее)"),
			25,
			250,
			cfg.animationSpeedPercent,
			QStringLiteral("%"),
			[](int v) {
				Willwix::Settings::Instance().mutableData().animationSpeedPercent = v;
				Willwix::Settings::Instance().notifyChanged(false, false, true, false);
			});

		AddIntSlider(
			content,
			QStringLiteral("Замедление анимаций (Slow-Mo множитель)"),
			1,
			5,
			cfg.animationSlowMultiplier,
			QStringLiteral("x"),
			[](int v) {
				Willwix::Settings::Instance().mutableData().animationSlowMultiplier = v;
				Willwix::Settings::Instance().notifyChanged(false, false, true, false);
			});

		Ui::AddSkip(content);
		Ui::AddDivider(content);
		Ui::AddSkip(content);
		Ui::AddSubsectionTitle(content, rpl::single(QStringLiteral("Motion Blur")));

		const auto mbBtn = AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Включить Motion Blur")),
			st::settingsButton,
			{ &st::menuIconExperimental });
		mbBtn->toggleOn(rpl::single(cfg.motionBlurEnabled));
		mbBtn->toggledChanges() | rpl::on_next([](bool v) {
			Willwix::Settings::Instance().mutableData().motionBlurEnabled = v;
			Willwix::Settings::Instance().notifyChanged(false, false, false, true);
		}, mbBtn->lifetime());

		const auto dirBtn = AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Направленный Motion Blur (по оси прокрутки)")),
			st::settingsButton,
			{ &st::menuIconManage });
		dirBtn->toggleOn(rpl::single(cfg.motionBlurDirectional));
		dirBtn->toggledChanges() | rpl::on_next([](bool v) {
			Willwix::Settings::Instance().mutableData().motionBlurDirectional = v;
			Willwix::Settings::Instance().notifyChanged(false, false, false, true);
		}, dirBtn->lifetime());

		AddIntSlider(
			content,
			QStringLiteral("Интенсивность Motion Blur"),
			0,
			100,
			cfg.motionBlurIntensity,
			QStringLiteral("%"),
			[](int v) {
				Willwix::Settings::Instance().mutableData().motionBlurIntensity = v;
				Willwix::Settings::Instance().notifyChanged(false, false, false, true);
			});

		AddIntSlider(
			content,
			QStringLiteral("Порог скорости срабатывания"),
			4,
			40,
			cfg.motionBlurThreshold,
			QStringLiteral(" px"),
			[](int v) {
				Willwix::Settings::Instance().mutableData().motionBlurThreshold = v;
				Willwix::Settings::Instance().notifyChanged(false, false, false, true);
			});

		AddIntSlider(
			content,
			QStringLiteral("Максимальный радиус Motion Blur"),
			2,
			24,
			cfg.motionBlurMaxRadius,
			QStringLiteral(" px"),
			[](int v) {
				Willwix::Settings::Instance().mutableData().motionBlurMaxRadius = v;
				Willwix::Settings::Instance().notifyChanged(false, false, false, true);
			});

		Ui::AddSkip(content);
		Ui::ResizeFitChild(this, content);
	}
};

// ---------------------------------------------------------------------------
// 5. Installed Plugins Section (exteraGram-style)
// ---------------------------------------------------------------------------
class WillwixPlugins final : public Section<WillwixPlugins> {
public:
	WillwixPlugins(QWidget *parent, not_null<Window::SessionController*> controller)
	: Section(parent, controller) {
		setupContent();
	}

	[[nodiscard]] rpl::producer<QString> title() override {
		return rpl::single(QStringLiteral("Плагины Willwixgram"));
	}

private:
	void rebuildList(not_null<Ui::VerticalLayout*> listContainer) {
		listContainer->clear();
		const auto &plugins = Willwix::Plugins::Manager::Instance().plugins();
		if (plugins.empty()) {
			Ui::AddDividerText(
				listContainer,
				rpl::single(QStringLiteral("Плагины ещё не установлены. Открой «Каталог плагинов (VPS)» или импортируй файл .wwgplugin / .plugin с ПК.")));
			return;
		}
		for (const auto &plugin : plugins) {
			const auto copy = plugin;
			const auto btn = AddButtonWithLabel(
				listContainer,
				rpl::single(QStringLiteral("%1 v%2").arg(copy.name, copy.version)),
				rpl::single(copy.enabled ? QStringLiteral("Вкл") : QStringLiteral("Выкл")),
				st::settingsButton,
				{ copy.format == Willwix::Plugins::PluginFormat::PythonExtera
					? &st::menuIconExperimental
					: &st::menuIconManage });
			btn->addClickHandler([=] {
				ShowPluginSettingsBox(controller(), copy, [=] {
					rebuildList(listContainer);
				});
			});
			const auto toggleBtn = AddButtonWithIcon(
				listContainer,
				rpl::single(QStringLiteral("Активировать «%1»").arg(copy.name)),
				st::settingsButtonNoIcon);
			toggleBtn->toggleOn(rpl::single(copy.enabled));
			toggleBtn->toggledChanges() | rpl::on_next([pid = copy.id](bool v) {
				Willwix::Plugins::Manager::Instance().setPluginEnabled(pid, v);
			}, toggleBtn->lifetime());
			Ui::AddDivider(listContainer);
		}
	}

	void setupContent() {
		const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
		const auto listWrapState = content->lifetime().make_state<QPointer<Ui::VerticalLayout>>();

		Ui::AddSkip(content);
		AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Открыть каталог плагинов (VPS)")),
			st::settingsButton,
			{ &st::menuIconDownload }
		)->addClickHandler([=] { showOther(WillwixCatalogId()); });

		AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Импортировать плагин (.wwgplugin / .plugin)")),
			st::settingsButton,
			{ &st::menuIconShowInFolder }
		)->addClickHandler([=] {
			FileDialog::GetOpenPath(
				this,
				QStringLiteral("Выбор плагина Willwixgram"),
				QStringLiteral("Willwixgram Plugins (*.wwgplugin *.plugin)"),
				crl::guard(this, [ctrl = controller(), listWrapState, this](FileDialog::OpenResult res) {
					if (res.paths.isEmpty()) return;
					QString err;
					if (Willwix::Plugins::Manager::Instance().importPluginFile(res.paths.front(), &err)) {
						ctrl->showToast(QStringLiteral("Плагин установлен и активирован!"));
						if (*listWrapState) rebuildList(listWrapState->data());
					} else {
						ctrl->showToast(err);
					}
				}));
		});

		AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Открыть папку плагинов")),
			st::settingsButton,
			{ &st::menuIconShowInFolder }
		)->addClickHandler([] {
			File::ShowInFolder(Willwix::Settings::Instance().pluginsDir());
		});

		AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Перезагрузить список плагинов")),
			st::settingsButton,
			{ &st::menuIconSettings }
		)->addClickHandler([=] {
			Willwix::Plugins::Manager::Instance().reload();
			if (*listWrapState) rebuildList(listWrapState->data());
			controller()->showToast(QStringLiteral("Плагины перезагружены."));
		});

		AddButtonWithLabel(
			content,
			rpl::single(QStringLiteral("Путь к Python (для .plugin exteraGram)")),
			rpl::single(Willwix::Settings::Instance().data().pythonExecutable),
			st::settingsButton,
			{ &st::menuIconEdit }
		)->addClickHandler([=] {
			ShowTextInputBox(
				controller(),
				QStringLiteral("Исполняемый файл Python 3"),
				QStringLiteral("python"),
				Willwix::Settings::Instance().data().pythonExecutable,
				[ctrl = controller()](QString path) {
					if (!path.isEmpty()) {
						Willwix::Settings::Instance().mutableData().pythonExecutable = path;
						Willwix::Settings::Instance().notifyChanged();
						ctrl->showToast(QStringLiteral("Путь к Python сохранён."));
					}
				});
		});

		Ui::AddSkip(content);
		Ui::AddDivider(content);
		Ui::AddSkip(content);
		Ui::AddSubsectionTitle(content, rpl::single(QStringLiteral("Установленные плагины")));

		const auto listWrap = content->add(object_ptr<Ui::VerticalLayout>(content));
		*listWrapState = listWrap;
		rebuildList(listWrap);
		Willwix::Plugins::Manager::Instance().changed() | rpl::on_next([=] {
			if (*listWrapState) rebuildList(listWrapState->data());
		}, lifetime());

		Ui::AddSkip(content);
		Ui::ResizeFitChild(this, content);
	}
};

// ---------------------------------------------------------------------------
// 6. VPS Plugin Catalog Section
// ---------------------------------------------------------------------------
class WillwixCatalog final : public Section<WillwixCatalog> {
public:
	WillwixCatalog(QWidget *parent, not_null<Window::SessionController*> controller)
	: Section(parent, controller) {
		setupContent();
	}

	[[nodiscard]] rpl::producer<QString> title() override {
		return rpl::single(QStringLiteral("Каталог плагинов (VPS)"));
	}

private:
	void renderCatalog(
			not_null<Ui::VerticalLayout*> listContainer,
			const Willwix::Catalog::CatalogFetchResult &res) {
		listContainer->clear();
		if (!res.ok) {
			Ui::AddDividerText(
				listContainer,
				rpl::single(QStringLiteral("Не удалось загрузить каталог:\n%1").arg(res.error)));
			return;
		}
		if (res.plugins.empty()) {
			Ui::AddDividerText(
				listContainer,
				rpl::single(QStringLiteral("В каталоге %1 пока нет плагинов.").arg(res.repoName)));
			return;
		}

		Ui::AddSubsectionTitle(
			listContainer,
			rpl::single(QStringLiteral("%1 (%2 шт.)").arg(res.repoName).arg(res.plugins.size())));

		for (const auto &entry : res.plugins) {
			const auto copy = entry;
			const auto *installed = Willwix::Plugins::Manager::Instance().findById(copy.id);
			QString status = QStringLiteral("Установить");
			if (installed) {
				const int cmp = Willwix::Math::CompareSemver(
					copy.version.toStdString(),
					installed->version.toStdString());
				status = (cmp > 0)
					? QStringLiteral("Обновить → v%1").arg(copy.version)
					: QStringLiteral("Установлено");
			}

			const auto btn = AddButtonWithLabel(
				listContainer,
				rpl::single(QStringLiteral("%1 v%2").arg(copy.name, copy.version)),
				rpl::single(status),
				st::settingsButton,
				{ &st::menuIconDownload });
			btn->addClickHandler([=, weak = QPointer<QWidget>(this)] {
				controller()->showToast(QStringLiteral("Скачиваю «%1»...").arg(copy.name));
				Willwix::Catalog::Client::Instance().downloadAndInstall(
					copy,
					[ctrl = controller(), weak, listContainer, res, this](Willwix::Catalog::InstallResult r) {
						ctrl->showToast(r.message);
						if (weak && r.ok) {
							renderCatalog(listContainer, res);
						}
					});
			});

			if (!copy.description.isEmpty()) {
				Ui::AddDividerText(
					listContainer,
					rpl::single(QStringLiteral("%1\nАвтор: %2 • Категория: %3")
						.arg(copy.description, copy.author, copy.category)));
			}
		}
	}

	void fetchNow(not_null<Ui::VerticalLayout*> listContainer) {
		listContainer->clear();
		Ui::AddDividerText(
			listContainer,
			rpl::single(QStringLiteral("Загрузка каталога с %1...")
				.arg(Willwix::Settings::Instance().data().catalogUrl)));

		QPointer<QWidget> weak(this);
		Willwix::Catalog::Client::Instance().fetchCatalog(
			[this, weak, listContainer](Willwix::Catalog::CatalogFetchResult res) {
				if (!weak) return;
				renderCatalog(listContainer, res);
			});
	}

	void setupContent() {
		const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
		const auto urlVar = content->lifetime().make_state<rpl::variable<QString>>(
			Willwix::Settings::Instance().data().catalogUrl);
		const auto listWrapState = content->lifetime().make_state<QPointer<Ui::VerticalLayout>>();

		Ui::AddSkip(content);

		AddButtonWithLabel(
			content,
			rpl::single(QStringLiteral("URL каталога VPS")),
			urlVar->value(),
			st::settingsButton,
			{ &st::menuIconNetwork }
		)->addClickHandler([=] {
			ShowTextInputBox(
				controller(),
				QStringLiteral("Адрес catalog.json на VPS"),
				QString::fromLatin1(Willwix::kDefaultCatalogUrl),
				Willwix::Settings::Instance().data().catalogUrl,
				[=](QString nextUrl) {
					if (!nextUrl.isEmpty()) {
						Willwix::Settings::Instance().mutableData().catalogUrl = nextUrl;
						Willwix::Settings::Instance().notifyChanged();
						*urlVar = nextUrl;
						if (*listWrapState) fetchNow(listWrapState->data());
					}
				});
		});

		AddButtonWithIcon(
			content,
			rpl::single(QStringLiteral("Обновить каталог плагинов")),
			st::settingsButton,
			{ &st::menuIconDownload }
		)->addClickHandler([=] {
			if (*listWrapState) fetchNow(listWrapState->data());
		});

		Ui::AddSkip(content);
		Ui::AddDivider(content);
		Ui::AddSkip(content);

		const auto listWrap = content->add(object_ptr<Ui::VerticalLayout>(content));
		*listWrapState = listWrap;
		fetchNow(listWrap);

		Ui::AddSkip(content);
		Ui::ResizeFitChild(this, content);
	}
};

} // namespace

Type WillwixId() {
	return WillwixMain::Id();
}

Type WillwixGlassId() {
	return WillwixGlass::Id();
}

Type WillwixWallpaperId() {
	return WillwixWallpaper::Id();
}

Type WillwixAnimationsId() {
	return WillwixAnimations::Id();
}

Type WillwixPluginsId() {
	return WillwixPlugins::Id();
}

Type WillwixCatalogId() {
	return WillwixCatalog::Id();
}

} // namespace Settings
