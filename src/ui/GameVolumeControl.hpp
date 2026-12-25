#pragma once

#include <QHBoxLayout>
#include <QLabel>
#include <QSlider>

namespace rgba {

// Both the quick menu and the settings page use the same scale and readout.
inline QSlider* addGameVolumeControl(QHBoxLayout* layout, int value, const QString& title) {
    auto* slider = new QSlider(Qt::Horizontal);
    slider->setObjectName(QStringLiteral("gameVolume"));
    slider->setRange(0, 100);
    slider->setMinimumWidth(125);
    slider->setValue(value);
    slider->setAccessibleName(title);
    auto* label = new QLabel(title);
    label->setBuddy(slider);
    auto* percentage = new QLabel;
    percentage->setMinimumWidth(percentage->fontMetrics().horizontalAdvance(QStringLiteral("100%")));
    percentage->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    const auto update = [percentage](int level) {
        percentage->setText(QStringLiteral("%1%").arg(level));
    };
    update(slider->value());
    QObject::connect(slider, &QSlider::valueChanged, percentage, update);
    layout->addWidget(label);
    layout->addWidget(slider, 1);
    layout->addWidget(percentage);
    return slider;
}

} // namespace rgba
