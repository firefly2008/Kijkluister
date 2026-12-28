package com.hometv.launcher;

/** Kijkluister: één zender (live tv of radio). {@link #id} blijft gelijk zolang bron en adres gelijk blijven. */
final class KlChannel {
    final String name;
    final String logo;
    final String group;
    final String url;
    /** Het tvg-id van de lijst, of leeg. */
    final String epgId;
    /** Extra kopregels die de lijst voorschrijft; leeg als er geen zijn. */
    final String userAgent;
    final String referrer;
    /** Kanaalnummer van de aanbieder (tvg-chno), of 0. */
    final int number;

    KlChannel(String name, String logo, String group, String url, String epgId, String userAgent, String referrer,
              int number) {
        this.name = name;
        this.logo = logo == null ? "" : logo;
        this.group = group == null ? "" : group;
        this.url = url;
        this.epgId = epgId == null ? "" : epgId;
        this.userAgent = userAgent == null ? "" : userAgent;
        this.referrer = referrer == null ? "" : referrer;
        this.number = number;
    }

    KlChannel(String name, String logo, String group, String url, String epgId) {
        this(name, logo, group, url, epgId, "", "", 0);
    }

    String id() {
        return url;
    }
}
