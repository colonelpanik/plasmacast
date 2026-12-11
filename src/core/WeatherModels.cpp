#include "WeatherModels.h"

#include <QLocale>
#include <QTimeZone>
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
    case HourLabelRole: {
        if (index.row() == 0) {
            return QStringLiteral("Now");
        }
        const QString clock = WeatherUtils::formatClock(h.timestamp, m_use12HourClock, false);
        if (h.timestamp.isValid() && m_items.at(index.row() - 1).timestamp.isValid()
            && h.timestamp.date() != m_items.at(index.row() - 1).timestamp.date()) {
            return QStringLiteral("%1 %2").arg(h.timestamp.toString(QStringLiteral("ddd")), clock);
        }
        return clock;
    }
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

void HourlyForecastModel::setUse12HourClock(bool use12h)
{
    if (m_use12HourClock == use12h) {
        return;
    }
    m_use12HourClock = use12h;
    if (!m_items.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(rowCount() - 1), {HourLabelRole});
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
        return WeatherUtils::formatClock(d.sunrise, m_use12HourClock, true);
    case SunsetRole:
        return WeatherUtils::formatClock(d.sunset, m_use12HourClock, true);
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

void DailyForecastModel::setUse12HourClock(bool use12h)
{
    if (m_use12HourClock == use12h) {
        return;
    }
    m_use12HourClock = use12h;
    if (!m_items.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(rowCount() - 1), {SunriseRole, SunsetRole});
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
    const CityWeatherSummary sum = m_summaries.value(loc.id);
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
    case HasWeatherRole:
        return sum.valid;
    case TempTextRole:
        return sum.valid ? formatTempText(sum.temperatureC, true) : QStringLiteral("--°");
    case TempShortRole:
        return sum.valid ? formatTempText(sum.temperatureC, false) : QString();
    case ConditionTextRole:
        return sum.valid ? sum.conditionText : QString();
    case IconNameRole:
        return sum.valid ? sum.iconName : QStringLiteral("mark-location");
    case LocalTimeTextRole:
        return computeLocalTime(loc, sum);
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
        {HasWeatherRole, QByteArrayLiteral("hasWeather")},
        {TempTextRole, QByteArrayLiteral("tempText")},
        {TempShortRole, QByteArrayLiteral("tempShort")},
        {ConditionTextRole, QByteArrayLiteral("conditionText")},
        {IconNameRole, QByteArrayLiteral("iconName")},
        {LocalTimeTextRole, QByteArrayLiteral("localTimeText")},
    };
}

QString SavedLocationsModel::formatTempText(double tempC, bool withUnit) const
{
    const int val = qRound(m_imperial ? WeatherUtils::celsiusToFahrenheit(tempC) : tempC);
    if (!withUnit) {
        return QStringLiteral("%1°").arg(val);
    }
    return QStringLiteral("%1°%2").arg(val).arg(m_imperial ? QStringLiteral("F") : QStringLiteral("C"));
}

QString SavedLocationsModel::computeLocalTime(const LocationInfo &loc, const CityWeatherSummary &sum) const
{
    QString tzId = loc.timezone.trimmed();
    if ((tzId.isEmpty() || tzId == QStringLiteral("auto")) && !sum.timezone.isEmpty()) {
        tzId = sum.timezone;
    }
    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    if (!tzId.isEmpty() && tzId != QStringLiteral("auto")) {
        const QTimeZone tz(tzId.toUtf8());
        if (tz.isValid()) {
            return WeatherUtils::formatClock(nowUtc.toTimeZone(tz), m_use12HourClock, true);
        }
    }
    // Graceful solar-longitude fallback if timezone wasn't resolved yet
    const int approxOffsetSecs = qRound(loc.longitude / 15.0) * 3600;
    return WeatherUtils::formatClock(nowUtc.toOffsetFromUtc(approxOffsetSecs), m_use12HourClock, true);
}

void SavedLocationsModel::setLocations(const QVector<LocationInfo> &locations, int activeIndex)
{
    beginResetModel();
    m_locations = locations;
    m_activeIndex = activeIndex;
    endResetModel();
    Q_EMIT dataUpdated();
}

void SavedLocationsModel::setImperial(bool imperial)
{
    if (m_imperial == imperial) {
        return;
    }
    m_imperial = imperial;
    if (!m_locations.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(rowCount() - 1), {TempTextRole, TempShortRole});
    }
    Q_EMIT dataUpdated();
}

void SavedLocationsModel::setUse12HourClock(bool use12h)
{
    if (m_use12HourClock == use12h) {
        return;
    }
    m_use12HourClock = use12h;
    refreshLocalTimes();
    Q_EMIT dataUpdated();
}

void SavedLocationsModel::setSummary(const QString &locationId, const CityWeatherSummary &summary)
{
    if (locationId.isEmpty() || !summary.valid) {
        return;
    }
    m_summaries.insert(locationId, summary);
    for (int i = 0; i < m_locations.size(); ++i) {
        if (m_locations.at(i).id == locationId) {
            const QModelIndex idx = index(i);
            Q_EMIT dataChanged(idx, idx,
                               {HasWeatherRole, TempTextRole, TempShortRole,
                                ConditionTextRole, IconNameRole, LocalTimeTextRole});
        }
    }
    Q_EMIT dataUpdated();
}

void SavedLocationsModel::setSummaries(const QHash<QString, CityWeatherSummary> &summaries)
{
    if (summaries.isEmpty()) {
        return;
    }
    for (auto it = summaries.constBegin(); it != summaries.constEnd(); ++it) {
        if (it.value().valid) {
            m_summaries.insert(it.key(), it.value());
        }
    }
    if (!m_locations.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(rowCount() - 1),
                           {HasWeatherRole, TempTextRole, TempShortRole,
                            ConditionTextRole, IconNameRole, LocalTimeTextRole});
    }
    Q_EMIT dataUpdated();
}

void SavedLocationsModel::refreshLocalTimes()
{
    if (!m_locations.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(rowCount() - 1), {LocalTimeTextRole});
    }
}

QVariantList SavedLocationsModel::mapPins() const
{
    QVariantList list;
    list.reserve(m_locations.size());
    for (int i = 0; i < m_locations.size(); ++i) {
        const LocationInfo &loc = m_locations.at(i);
        const CityWeatherSummary sum = m_summaries.value(loc.id);
        list.append(QVariantMap{
            {QStringLiteral("index"), i},
            {QStringLiteral("id"), loc.id},
            {QStringLiteral("name"), loc.name},
            {QStringLiteral("displayName"), loc.displayName()},
            {QStringLiteral("lat"), loc.latitude},
            {QStringLiteral("lon"), loc.longitude},
            {QStringLiteral("isActive"), i == m_activeIndex},
            {QStringLiteral("hasWeather"), sum.valid},
            {QStringLiteral("tempShort"), sum.valid ? formatTempText(sum.temperatureC, false) : QString()},
            {QStringLiteral("tempText"), sum.valid ? formatTempText(sum.temperatureC, true) : QString()},
            {QStringLiteral("conditionText"), sum.valid ? sum.conditionText : QString()},
            {QStringLiteral("iconName"), sum.valid ? sum.iconName : QStringLiteral("mark-location")},
            {QStringLiteral("localTimeText"), computeLocalTime(loc, sum)},
        });
    }
    return list;
}

} // namespace PlasmaCast
