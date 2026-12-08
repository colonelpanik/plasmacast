#pragma once

#include "WeatherTypes.h"

#include <QAbstractListModel>
#include <QVector>
#include <QtQml/qqmlregistration.h>

namespace PlasmaCast {

class HourlyForecastModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by WeatherController")
    Q_PROPERTY(int count READ rowCount NOTIFY dataUpdated)

public:
    enum Roles {
        TimestampRole = Qt::UserRole + 1,
        HourLabelRole,
        TemperatureCRole,
        TemperatureDisplayRole,
        PrecipitationProbRole,
        PrecipitationMmRole,
        WindSpeedKmhRole,
        WindDirectionDegRole,
        CloudCoverRole,
        IconNameRole,
        IsDayRole,
    };

    explicit HourlyForecastModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setItems(const QVector<HourlyForecast> &items);
    void setImperial(bool imperial);
    const QVector<HourlyForecast> &items() const { return m_items; }

Q_SIGNALS:
    void dataUpdated();

private:
    QVector<HourlyForecast> m_items;
    bool m_imperial = false;
};

class DailyForecastModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by WeatherController")
    Q_PROPERTY(int count READ rowCount NOTIFY dataUpdated)
    Q_PROPERTY(double periodMinTemp READ periodMinTemp NOTIFY dataUpdated)
    Q_PROPERTY(double periodMaxTemp READ periodMaxTemp NOTIFY dataUpdated)

public:
    enum Roles {
        DateRole = Qt::UserRole + 1,
        DayLabelRole,
        ShortDateRole,
        TempMaxCRole,
        TempMinCRole,
        TempMaxDisplayRole,
        TempMinDisplayRole,
        PrecipitationProbRole,
        PrecipitationSumMmRole,
        WindSpeedMaxKmhRole,
        UvIndexMaxRole,
        SunriseRole,
        SunsetRole,
        IconNameRole,
        ConditionTextRole,
    };

    explicit DailyForecastModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setItems(const QVector<DailyForecast> &items);
    void setImperial(bool imperial);

    double periodMinTemp() const { return m_periodMinTemp; }
    double periodMaxTemp() const { return m_periodMaxTemp; }
    const QVector<DailyForecast> &items() const { return m_items; }

Q_SIGNALS:
    void dataUpdated();

private:
    void recomputeBounds();

    QVector<DailyForecast> m_items;
    bool m_imperial = false;
    double m_periodMinTemp = 0.0;
    double m_periodMaxTemp = 30.0;
};

class SavedLocationsModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by WeatherController")
    Q_PROPERTY(int count READ rowCount NOTIFY dataUpdated)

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
        IsActiveRole,
        LocationRole,
    };

    explicit SavedLocationsModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setLocations(const QVector<LocationInfo> &locations, int activeIndex);

Q_SIGNALS:
    void dataUpdated();

private:
    QVector<LocationInfo> m_locations;
    int m_activeIndex = -1;
};

} // namespace PlasmaCast
