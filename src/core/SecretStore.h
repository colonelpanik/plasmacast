#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace KWallet {
class Wallet;
}

namespace PlasmaCast {

class SecretStore : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by WeatherController")
    Q_PROPERTY(QString openWeatherMapApiKey READ openWeatherMapApiKey NOTIFY keysChanged)
    Q_PROPERTY(QString openMeteoApiKey READ openMeteoApiKey NOTIFY keysChanged)
    Q_PROPERTY(bool walletAvailable READ walletAvailable NOTIFY walletStateChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY walletStateChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY walletStateChanged)

public:
    explicit SecretStore(QObject *parent = nullptr);
    ~SecretStore() override;

    QString openWeatherMapApiKey() const { return m_owmKey; }
    QString openMeteoApiKey() const { return m_openMeteoKey; }
    bool walletAvailable() const { return m_walletAvailable; }
    bool ready() const { return m_ready; }
    QString statusMessage() const { return m_statusMessage; }

    Q_INVOKABLE void saveOpenWeatherMapApiKey(const QString &apiKey);
    Q_INVOKABLE void saveOpenMeteoApiKey(const QString &apiKey);
    Q_INVOKABLE void reload();

Q_SIGNALS:
    void keysChanged();
    void walletStateChanged();

private Q_SLOTS:
    void onWalletOpened(bool ok);

private:
    void openWalletAsync();
    void persistKey(const QString &entryName, const QString &value);
    void loadKeysFromWallet();
    void loadFallbackKeys();

    KWallet::Wallet *m_wallet = nullptr;
    QString m_owmKey;
    QString m_openMeteoKey;
    bool m_walletAvailable = false;
    bool m_ready = false;
    QString m_statusMessage;
};

} // namespace PlasmaCast
