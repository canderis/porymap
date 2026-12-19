#pragma once
#ifndef ICONITEMDELEGATE_H
#define ICONITEMDELEGATE_H

#include <QStyledItemDelegate>
#include <QComboBox>
#include <QPixmap>
#include <functional>

// Draws an icon next to each item in a dropdown, loaded from the item's text only when the row is painted
// (some lists have ~1,500 entries, so icons must not all be loaded up front).
class IconItemDelegate : public QStyledItemDelegate {
public:
    using Loader = std::function<QPixmap(const QString&)>;

    IconItemDelegate(const Loader &loader, const QSize &iconSize, QObject *parent);

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    // Shows icons in the combo's dropdown list and its type-to-search popup.
    static void install(QComboBox *combo, const Loader &loader, const QSize &listIconSize);
    // Shows the selected item's icon in the closed combo. Must be called again after combo->disconnect().
    static void showCurrentIcon(QComboBox *combo, const Loader &loader);

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override;

private:
    Loader loader;
    QSize iconSize;
    mutable bool sizing = false;
};

#endif // ICONITEMDELEGATE_H
