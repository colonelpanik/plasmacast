#include "WeatherModels.h"

#include <QLocale>
#include <QtMath>
#include <algorithm>

namespace PlasmaCast {

// --- HourlyForecastModel ---

HourlyForecastModel::HourlyForecastModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int HourlyForecastModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant HourlyForecastModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const HourlyForecast &h = m_items.at(index.row());
    const double displayTemp = m_imperial ? WeatherUtils::celsiusToFahrenheit(h.temperatureC)
                                          : h.temperatureC;

    switch (role) {
    case TimestampRole:
        return h.timestamp;
    case HourLabelRole:
        return (index.row() == 0) ? QStringLiteral("Now")
                                  : h.timestamp.toString(QStringLiteral("HH:00"));
    case TemperatureCRole:
        return h.temperatureC;
    case TemperatureDisplayRole:
        return qRound(displayTemp);
    case PrecipitationProbRole:
        return h.precipitationProb;
    case PrecipitationMmRole:
        return h.precipitationMm;
    case WindSpeedKmhRole:
        return h.windSpeedKmh;
    case WindDirectionDegRole:
        return h.windDirectionDeg;
    case CloudCoverRole:
        return h.cloudCover;
    case IconNameRole:
        return h.iconName;
    case IsDayRole:
        return h.isDay;
    default:
        return {};
    }
}

QHash<int, QByteArray> HourlyForecastModel::roleNames() const
{
    return {
        {TimestampRole, QByteArrayLiteral("timestamp")},
        {HourLabelRole, QByteArrayLiteral("hourLabel")},
        {TemperatureCRole, QByteArrayLiteral("temperatureC")},
        {TemperatureDisplayRole, QByteArrayLiteral("temperatureDisplay")},
        {PrecipitationProbRole, QByteArrayLiteral("precipitationProb")},
        {PrecipitationMmRole, QByteArrayLiteral("precipitationMm")},
        {WindSpeedKmhRole, QByteArrayLiteral("windSpeedKmh")},
        {WindDirectionDegRole, QByteArrayLiteral("windDirectionDeg")},
        {CloudCoverRole, QByteArrayLiteral("cloudCover")},
        {IconNameRole, QByteArrayLiteral("iconName")},
        {IsDayRole, QByteArrayLiteral("isDay")},
    };
}

void HourlyForecastModel::setItems(const QVector<HourlyForecast> &items)
{
    beginResetModel();
    m_items = items;
    endResetModel();
    Q_EMIT dataUpdated();
}

void HourlyForecastModel::setImperial(bool imperial)
{
    if (m_imperial == imperial) {
        return;
    }
    m_imperial = imperial;
    if (!m_items.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(rowCount() - 1), {TemperatureDisplayRole});
    }
    Q_EMIT dataUpdated();
}

// --- DailyForecastModel ---

DailyForecastModel::DailyForecastModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int DailyForecastModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant DailyForecastModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const DailyForecast &d = m_items.at(index.row());
    const double maxDisp = m_imperial ? WeatherUtils::celsiusToFahrenheit(d.tempMaxC) : d.tempMaxC;
    const double minDisp = m_imperial ? WeatherUtils::celsiusToFahrenheit(d.tempMinC) : d.tempMinC;

    switch (role) {
    case DateRole:
        return d.date;
    case DayLabelRole: {
        if (index.row() == 0) {
            return QStringLiteral("Today");
        }
        if (index.row() == 1) {
            return QStringLiteral("Tomorrow");
        }
        return QLocale().toString(d.date, QStringLiteral("ddd"));
    }
    case ShortDateRole:
        return QLocale().toString(d.date, QStringLiteral("MMM d"));
    case TempMaxCRole:
        return d.tempMaxC;
    case TempMinCRole:
        return d.tempMinC;
    case TempMaxDisplayRole:
        return qRound(maxDisp);
    case TempMinDisplayRole:
        return qRound(minDisp);
    case PrecipitationProbRole:
        return d.precipitationProbMax;
    case PrecipitationSumMmRole:
        return d.precipitationSumMm;
    case WindSpeedMaxKmhRole:
        return d.windSpeedMaxKmh;
    case UvIndexMaxRole:
        return d.uvIndexMax;
    case SunriseRole:
        return d.sunrise.isValid() ? d.sunrise.toString(QStringLiteral("HH:mm"))
                                   : QStringLiteral("--:--");
    case SunsetRole:
        return d.sunset.isValid() ? d.sunset.toString(QStringLiteral("HH:mm"))
                                  : QStringLiteral("--:--");
    case IconNameRole:
        return d.iconName;
    case ConditionTextRole:
        return d.conditionText;
    default:
        return {};
    }
}

QHash<int, QByteArray> DailyForecastModel::roleNames() const
{
    return {
        {DateRole, QByteArrayLiteral("date")},
        {DayLabelRole, QByteArrayLiteral("dayLabel")},
        {ShortDateRole, QByteArrayLiteral("shortDate")},
        {TempMaxCRole, QByteArrayLiteral("tempMaxC")},
        {TempMinCRole, QByteArrayLiteral("tempMinC")},
        {TempMaxDisplayRole, QByteArrayLiteral("tempMaxDisplay")},
        {TempMinDisplayRole, QByteArrayLiteral("tempMinDisplay")},
        {PrecipitationProbRole, QByteArrayLiteral("precipitationProb")},
        {PrecipitationSumMmRole, QByteArrayLiteral("precipitationSumMm")},
        {WindSpeedMaxKmhRole, QByteArrayLiteral("windSpeedMaxKmh")},
        {UvIndexMaxRole, QByteArrayLiteral("uvIndexMax")},
        {SunriseRole, QByteArrayLiteral("sunrise")},
        {SunsetRole, QByteArrayLiteral("sunset")},
        {IconNameRole, QByteArrayLiteral("iconName")},
        {ConditionTextRole, QByteArrayLiteral("conditionText")},
    };
}

void DailyForecastModel::setItems(const QVector<DailyForecast> &items)
{
    beginResetModel();
    m_items = items;
    recomputeBounds();
    endResetModel();
    Q_EMIT dataUpdated();
}

void DailyForecastModel::setImperial(bool imperial)
{
    if (m_imperial == imperial) {
        return;
    }
    m_imperial = imperial;
    recomputeBounds();
    if (!m_items.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(rowCount() - 1), {TempMaxDisplayRole, TempMinDisplayRole});
    }
    Q_EMIT dataUpdated();
}

void DailyForecastModel::recomputeBounds()
{
    if (m_items.isEmpty()) {
        m_periodMinTemp = 0.0;
        m_periodMaxTemp = 30.0;
        return;
    }
    double lo = 1e9;
    double hi = -1e9;
    for (const DailyForecast &d : m_items) {
        const double mn = m_imperial ? WeatherUtils::celsiusToFahrenheit(d.tempMinC) : d.tempMinC;
        const double mx = m_imperial ? WeatherUtils::celsiusToFahrenheit(d.tempMaxC) : d.tempMaxC;
        lo = std::min(lo, mn);
        hi = std::max(hi, mx);
    }
    m_periodMinTemp = lo;
    m_periodMaxTemp = (hi > lo) ? hi : lo + 1.0;
}

// --- SavedLocationsModel ---

SavedLocationsModel::SavedLocationsModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int SavedLocationsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_locations.size());
}

QVariant SavedLocationsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_locations.size()) {
        return {};
    }
    const LocationInfo &loc = m_locations.at(index.row());
    switch (role) {
    case IdRole:
        return loc.id;
    case NameRole:
        return loc.name;
    case RegionRole:
        return loc.region;
    case CountryRole:
        return loc.country;
    case CountryCodeRole:
        return loc.countryCode;
    case LatitudeRole:
        return loc.latitude;
    case LongitudeRole:
        return loc.longitude;
    case TimezoneRole:
        return loc.timezone;
    case DisplayNameRole:
        return loc.displayName();
    case IsActiveRole:
        return index.row() == m_activeIndex;
    case LocationRole:
        return QVariant::fromValue(loc);
    default:
        return {};
    }
}

QHash<int, QByteArray> SavedLocationsModel::roleNames() const
{
    return {
        {IdRole, QByteArrayLiteral("locationId")},
        {NameRole, QByteArrayLiteral("name")},
        {RegionRole, QByteArrayLiteral("region")},
        {CountryRole, QByteArrayLiteral("country")},
        {CountryCodeRole, QByteArrayLiteral("countryCode")},
        {LatitudeRole, QByteArrayLiteral("latitude")},
        {LongitudeRole, QByteArrayLiteral("longitude")},
        {TimezoneRole, QByteArrayLiteral("timezone")},
        {DisplayNameRole, QByteArrayLiteral("displayName")},
        {IsActiveRole, QByteArrayLiteral("isActive")},
        {LocationRole, QByteArrayLiteral("location")},
    };
}

void SavedLocationsModel::setLocations(const QVector<LocationInfo> &locations, int activeIndex)
{
    beginResetModel();
    m_locations = locations;
    m_activeIndex = activeIndex;
    endResetModel();
    Q_EMIT dataUpdated();
}

} // namespace PlasmaCast
