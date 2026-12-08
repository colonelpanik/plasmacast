#pragma once

#include "WeatherTypes.h"

#include <QAbstractListModel>
#include <QPointer>
#include <QTimer>
#include <QVector>
#include <QtQml/qqmlregistration.h>

class QNetworkAccessManager;
class QNetworkReply;

namespace PlasmaCast {

class GeocodingService : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY resultsChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        RegionRole,
        CountryRole,
        CountryCodeRole,
        LatitudeRole,
        LongitudeRole,
        TimezoneRole,
        DisplayNameRole,
        LocationRole,
    };

    explicit GeocodingService(QObject *parent = nullptr);
    void setNetworkAccessManager(QNetworkAccessManager *nam);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool loading() const { return m_loading; }
    QString errorString() const { return m_errorString; }

    Q_INVOKABLE void search(const QString &query);
    Q_INVOKABLE void clear();
    Q_INVOKABLE PlasmaCast::LocationInfo locationAt(int index) const;

    static QVector<LocationInfo> parseOpenMeteoGeocodingJson(const QByteArray &data,
                                                             QString *errorOut = nullptr);

Q_SIGNALS:
    void loadingChanged();
    void errorChanged();
    void resultsChanged();

private Q_SLOTS:
    void executePendingSearch();

private:
    QNetworkAccessManager *m_nam = nullptr;
    bool m_ownsNam = false;
    QPointer<QNetworkReply> m_activeReply;
    QTimer m_debounceTimer;
    QString m_pendingQuery;
    QVector<LocationInfo> m_results;
    bool m_loading = false;
    QString m_errorString;
};

} // namespace PlasmaCast
