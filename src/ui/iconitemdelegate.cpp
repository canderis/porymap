#include "iconitemdelegate.h"

#include <QAbstractItemView>
#include <QCompleter>
#include <QListView>

IconItemDelegate::IconItemDelegate(const Loader &loader, const QSize &iconSize, QObject *parent)
    : QStyledItemDelegate(parent), loader(loader), iconSize(iconSize) {}

QSize IconItemDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const {
    this->sizing = true; // Don't load icons just to measure rows
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    this->sizing = false;
    return QSize(size.width() + this->iconSize.width() + 6, qMax(size.height(), this->iconSize.height() + 4));
}

void IconItemDelegate::initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const {
    QStyledItemDelegate::initStyleOption(option, index);
    if (this->sizing)
        return;
    const QPixmap pixmap = this->loader(index.data(Qt::DisplayRole).toString());
    option->decorationSize = this->iconSize;
    if (!pixmap.isNull()) {
        option->icon = QIcon(pixmap);
    } else {
        // Blank icon so the text lines up with rows that have one
        QPixmap blank(this->iconSize);
        blank.fill(Qt::transparent);
        option->icon = QIcon(blank);
    }
    option->features |= QStyleOptionViewItem::HasDecoration;
}

void IconItemDelegate::install(QComboBox *combo, const Loader &loader, const QSize &listIconSize) {
    combo->setItemDelegate(new IconItemDelegate(loader, listIconSize, combo));
    if (auto listView = qobject_cast<QListView*>(combo->view()))
        listView->setUniformItemSizes(true);
    if (combo->completer() && combo->completer()->popup()) {
        QAbstractItemView *popup = combo->completer()->popup();
        popup->setItemDelegate(new IconItemDelegate(loader, listIconSize, popup));
        if (auto popupView = qobject_cast<QListView*>(popup))
            popupView->setUniformItemSizes(true);
    }
    combo->setIconSize(QSize(32, 32));
}

void IconItemDelegate::showCurrentIcon(QComboBox *combo, const Loader &loader) {
    auto apply = [combo, loader](const QString &text) {
        const int index = combo->findText(text);
        if (index < 0)
            return;
        const QPixmap pixmap = loader(text);
        if (!pixmap.isNull())
            combo->setItemIcon(index, QIcon(pixmap));
    };
    QObject::connect(combo, &QComboBox::currentTextChanged, combo, apply);
    apply(combo->currentText());
}
