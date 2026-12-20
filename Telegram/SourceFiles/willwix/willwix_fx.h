/*
This file is part of Willwixgram (fork of Telegram Desktop).
GPU-friendly Live Wallpaper, Liquid Glass surface, Animation Curve, and Motion Blur engine.
*/
#pragma once

#include <QtCore/QRect>
#include <QtCore/QSize>
#include <QtGui/QPainter>
#include <QtWidgets/QWidget>

namespace Willwix::Fx {

// Initializes animation hooks and binds live config listeners.
void Initialize();

// Re-applies animation speed multiplier and easing curve overrides to tdesktop's anim:: globals.
void ApplyAnimationSettings();

// Paints the Willwixgram Live Wallpaper + Liquid Glass backdrop inside chat/section backgrounds.
// Returns true if handled (replacing default static background), false to fall back to Telegram default.
[[nodiscard]] bool PaintChatBackground(
	QPainter &p,
	QSize fill,
	QRect clip,
	QWidget *widget,
	bool paused);

// Paints a Liquid Glass specular rim, frost tint, and optional chromatic edge sheen over a surface.
void PaintLiquidGlassOverlay(QPainter &p, QRect rect, bool strong = false);

// Feeds vertical scroll delta from HistoryView::ListWidget into the Motion Blur velocity tracker.
void RecordListScroll(QWidget *widget, int deltaY);

// Paints velocity-driven directional Motion Blur trails & glass sheen at the end of ListWidget::paintEvent.
void PaintListMotionBlur(QPainter &p, QWidget *widget, QRect clip);

} // namespace Willwix::Fx
