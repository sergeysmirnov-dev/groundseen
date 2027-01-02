// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/hint_items.h"

#include <QAbstractListModel>
#include <QList>
#include <QtQml/qqmlregistration.h>

// Items in the order of their numbers. Only what is different changes, so the rows on the screen stay
// where they are while the search goes on.
template <typename Item>
class NumberedListModel : public QAbstractListModel
{
public:
    NumberedListModel(const QByteArray &role, QObject *parent) : QAbstractListModel(parent), m_role(role) {}

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_items.size()); }
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, m_role}}; }
    QVariant data(const QModelIndex &index, int role) const override
    {
        return checkIndex(index, CheckIndexOption::IndexIsValid) && role == Qt::UserRole
            ? QVariant::fromValue(m_items[index.row()]) : QVariant();
    }

    const QList<Item> &items() const { return m_items; }

    void setItems(const QList<Item> &items)
    {
        int row = 0;
        for (const Item &item : items) {
            while (row < m_items.size() && m_items[row].number < item.number)
                removeItem(row);
            if (row == m_items.size() || m_items[row].number != item.number) {
                beginInsertRows({}, row, row);
                m_items.insert(row, item);
                endInsertRows();
            } else if (m_items[row] != item) {
                m_items[row] = item;
                emit dataChanged(index(row), index(row));
            }
            ++row;
        }
        while (row < m_items.size())
            removeItem(row);
    }

private:
    void removeItem(int row)
    {
        beginRemoveRows({}, row, row);
        m_items.removeAt(row);
        endRemoveRows();
    }

    QByteArray m_role;
    QList<Item> m_items;
};

class HintGroupList : public NumberedListModel<HintGroupItem>
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Belongs to the search.")

public:
    explicit HintGroupList(QObject *parent = nullptr) : NumberedListModel("group", parent) {}
};

class HintList : public NumberedListModel<HintItem>
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Belongs to the search.")

public:
    explicit HintList(QObject *parent = nullptr) : NumberedListModel("hint", parent) {}
};
