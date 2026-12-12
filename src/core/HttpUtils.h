#pragma once

#include <QNetworkRequest>
#include <QUrl>

namespace PlasmaCast::HttpUtils {

inline QNetworkRequest makeRequest(const QUrl &url, bool bypassCache = false)
{
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    if (bypassCache) {
        req.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::AlwaysNetwork);
    }
    return req;
}

} // namespace PlasmaCast::HttpUtils
