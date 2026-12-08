#include "SecretStore.h"

#include <KConfigGroup>
#include <KSharedConfig>
#include <KWallet>

namespace PlasmaCast {

namespace {
const QString kWalletFolder = QStringLiteral("PlasmaCast");
const QString kOwmKeyEntry = QStringLiteral("openweathermap_api_key");
const QString kOpenMeteoKeyEntry = QStringLiteral("openmeteo_api_key");
} // namespace

SecretStore::SecretStore(QObject *parent)
    : QObject(parent)
{
    openWalletAsync();
}

SecretStore::~SecretStore()
{
    delete m_wallet;
    m_wallet = nullptr;
}

void SecretStore::openWalletAsync()
{
    if (!KWallet::Wallet::isEnabled()) {
        m_walletAvailable = false;
        m_ready = true;
        m_statusMessage = QStringLiteral("KWallet is disabled; API keys are stored in local config.");
        loadFallbackKeys();
        Q_EMIT walletStateChanged();
        return;
    }

    if (m_wallet) {
        delete m_wallet;
        m_wallet = nullptr;
    }

    m_wallet = KWallet::Wallet::openWallet(KWallet::Wallet::NetworkWallet(),
                                           0,
                                           KWallet::Wallet::Asynchronous);
    if (!m_wallet) {
        m_walletAvailable = false;
        m_ready = true;
        m_statusMessage = QStringLiteral("KWallet unavailable; API keys are stored in local config.");
        loadFallbackKeys();
        Q_EMIT walletStateChanged();
        return;
    }

    connect(m_wallet, &KWallet::Wallet::walletOpened, this, &SecretStore::onWalletOpened);
}

void SecretStore::onWalletOpened(bool ok)
{
    if (!ok || !m_wallet || !m_wallet->isOpen()) {
        m_walletAvailable = false;
        m_ready = true;
        m_statusMessage = QStringLiteral("KWallet could not be opened; using local config fallback.");
        loadFallbackKeys();
        Q_EMIT walletStateChanged();
        return;
    }

    if (!m_wallet->hasFolder(kWalletFolder)) {
        m_wallet->createFolder(kWalletFolder);
    }
    m_wallet->setFolder(kWalletFolder);

    m_walletAvailable = true;
    m_ready = true;
    m_statusMessage = QStringLiteral("Stored securely in KDE Wallet.");
    loadKeysFromWallet();
    Q_EMIT walletStateChanged();
}

void SecretStore::loadKeysFromWallet()
{
    if (!m_wallet || !m_wallet->isOpen()) {
        return;
    }

    QString owm;
    QString om;
    if (m_wallet->hasEntry(kOwmKeyEntry)) {
        m_wallet->readPassword(kOwmKeyEntry, owm);
    }
    if (m_wallet->hasEntry(kOpenMeteoKeyEntry)) {
        m_wallet->readPassword(kOpenMeteoKeyEntry, om);
    }

    if (owm != m_owmKey || om != m_openMeteoKey) {
        m_owmKey = owm.trimmed();
        m_openMeteoKey = om.trimmed();
        Q_EMIT keysChanged();
    }
}

void SecretStore::loadFallbackKeys()
{
    auto config = KSharedConfig::openConfig(QStringLiteral("plasmacastrc"));
    KConfigGroup grp = config->group(QStringLiteral("SecretsFallback"));
    const QString owm = grp.readEntry(kOwmKeyEntry, QString()).trimmed();
    const QString om = grp.readEntry(kOpenMeteoKeyEntry, QString()).trimmed();
    if (owm != m_owmKey || om != m_openMeteoKey) {
        m_owmKey = owm;
        m_openMeteoKey = om;
        Q_EMIT keysChanged();
    }
}

void SecretStore::persistKey(const QString &entryName, const QString &value)
{
    const QString trimmed = value.trimmed();
    if (m_walletAvailable && m_wallet && m_wallet->isOpen()) {
        m_wallet->setFolder(kWalletFolder);
        if (trimmed.isEmpty()) {
            m_wallet->removeEntry(entryName);
        } else {
            m_wallet->writePassword(entryName, trimmed);
        }
        return;
    }

    auto config = KSharedConfig::openConfig(QStringLiteral("plasmacastrc"));
    KConfigGroup grp = config->group(QStringLiteral("SecretsFallback"));
    if (trimmed.isEmpty()) {
        grp.deleteEntry(entryName);
    } else {
        grp.writeEntry(entryName, trimmed);
    }
    config->sync();
}

void SecretStore::saveOpenWeatherMapApiKey(const QString &apiKey)
{
    const QString trimmed = apiKey.trimmed();
    m_owmKey = trimmed;
    persistKey(kOwmKeyEntry, trimmed);
    Q_EMIT keysChanged();
}

void SecretStore::saveOpenMeteoApiKey(const QString &apiKey)
{
    const QString trimmed = apiKey.trimmed();
    m_openMeteoKey = trimmed;
    persistKey(kOpenMeteoKeyEntry, trimmed);
    Q_EMIT keysChanged();
}

void SecretStore::reload()
{
    if (m_walletAvailable && m_wallet && m_wallet->isOpen()) {
        loadKeysFromWallet();
    } else {
        openWalletAsync();
    }
}

} // namespace PlasmaCast
