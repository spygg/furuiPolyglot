#pragma once

#include <QAbstractListModel>
#include <QVariantList>
#include <QVariantMap>

// Generic list model for QML.  Roles are derived dynamically from the keys
// present in the stored maps, so new API fields become available to delegates
// without touching C++ again.
class VariantListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum BuiltInRole { ModelDataRole = Qt::UserRole + 1 };

    explicit VariantListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_items.size(); }
    void setMaxItems(int max) { m_maxItems = max; }
    int maxItems() const { return m_maxItems; }

    Q_INVOKABLE QVariantMap get(int row) const;
    Q_INVOKABLE QVariant valueAt(int row, const QString &key) const;
    Q_INVOKABLE int indexOf(const QString &key, const QVariant &value) const;

public slots:
    void setItems(const QVariantList &items);
    void appendItems(const QVariantList &items);
    void prependItem(const QVariantMap &item);
    void updateItem(int row, const QVariantMap &patch);
    void removeAt(int row);
    void clear();

signals:
    void countChanged();

private:
    void mergeRoles(const QVariantList &items);
    void dropOverflow();

    QVariantList m_items;
    QHash<int, QByteArray> m_roles;
    QHash<QByteArray, int> m_roleIds;
    int m_nextRole = ModelDataRole + 1;
    int m_maxItems = 0; // 0 = unlimited
};
