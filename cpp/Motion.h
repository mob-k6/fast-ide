#pragma once

#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QEasingCurve>
#include <QWidget>

// Small opacity animations for widgets. Animations are parented to the
// widget, so they die with it and need no deleteWhenFinished bookkeeping.
// durationMs <= 0 means "apply the final value now" (reduced-motion path).

namespace Motion
{
namespace detail
{
// Reuses the widget's opacity effect; creates one only when it has none.
// A non-opacity effect (e.g. a shadow) is left alone and yields nullptr.
inline QGraphicsOpacityEffect *opacityEffect(QWidget *widget)
{
    if (!widget)
        return nullptr;
    if (auto *effect = qobject_cast<QGraphicsOpacityEffect *>(widget->graphicsEffect()))
        return effect;
    if (widget->graphicsEffect())
        return nullptr;
    auto *effect = new QGraphicsOpacityEffect(widget);
    widget->setGraphicsEffect(effect);
    return effect;
}
} // namespace detail

inline QPropertyAnimation *opacity(QWidget *widget, double from, double to, int durationMs,
                                   QObject *parent = nullptr)
{
    auto *effect = detail::opacityEffect(widget);
    if (!effect)
        return nullptr;
    if (durationMs <= 0) {
        effect->setOpacity(to);
        return nullptr;
    }
    auto *animation = new QPropertyAnimation(effect, "opacity", parent ? parent : widget);
    animation->setStartValue(from);
    animation->setEndValue(to);
    animation->setDuration(durationMs);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    return animation;
}

inline void fadeIn(QWidget *widget, int durationMs = 180)
{
    if (!widget)
        return;
    widget->show();
    if (auto *animation = opacity(widget, 0.0, 1.0, durationMs, widget))
        animation->start();
}

inline void fadeOut(QWidget *widget, int durationMs = 150)
{
    if (!widget)
        return;
    auto *effect = detail::opacityEffect(widget);
    if (!effect) {
        widget->hide();
        return;
    }
    if (durationMs <= 0) {
        effect->setOpacity(0.0);
        widget->hide();
        return;
    }
    auto *animation = opacity(widget, effect->opacity(), 0.0, durationMs, widget);
    QObject::connect(animation, &QPropertyAnimation::finished, widget, [widget]() { widget->hide(); });
    animation->start();
}

} // namespace Motion
