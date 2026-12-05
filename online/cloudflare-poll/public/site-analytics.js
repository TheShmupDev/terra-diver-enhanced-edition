(() => {
    const measurementId = 'G-ZD2J8SK2EH';
    // The Google tag can include the browser URL even when page_location is set.
    // Limit collection to site navigation and conventional campaign labels.
    const queryValues = {
        edition: /^(arcade|enhanced|saturn|stv)$/, difficulty: /^(all|[1-8])$/,
        ship: /^(all|toryu|shiden|hoga|oubu)$/, verification: /^verified$/, page: /^[1-9][0-9]{0,6}$/,
        settings: /^(all|original|slowdown|no-slowdown|four-ships|reduced-lag|bonus-step|bonus-cap|bomb-stock)$/
    };
    const campaign = /^[a-z0-9][a-z0-9_-]{0,63}$/i;
    for (const [name, value] of new URLSearchParams(location.search)) {
        const rule = ['utm_source', 'utm_medium', 'utm_campaign'].includes(name) ? campaign :
            Object.hasOwn(queryValues, name) && queryValues[name];
        if (!rule || !rule.test(value)) return;
    }
    if (location.hash && !['#main', '#rankings', '#vote', '#setup', '#features', '#how-to-play', '#faq',
        '#analytics', '#replays', '#voting', '#enhanced-edition'].includes(location.hash)) return;
    const storageKey = 'shmupdev.analytics';
    const duration = 180 * 86400;
    const panel = document.querySelector('#analytics-choice');
    const settings = document.querySelector('#analytics-settings');
    if (!panel || !settings) return;

    const allow = panel.querySelector('[data-choice="allow"]');
    const decline = panel.querySelector('[data-choice="decline"]');
    let active = false;
    let openedFromSettings = false;
    let choice = readChoice();

    function readChoice() {
        try {
            const stored = JSON.parse(localStorage.getItem(storageKey));
            if (stored?.expires > Date.now() && ['allow', 'decline'].includes(stored.choice)) return stored.choice;
        } catch { /* Storage can be disabled by the browser. */ }
        return null;
    }

    function gtag() { window.dataLayer.push(arguments); }

    function start() {
        if (active) return;
        active = true;
        window.dataLayer = window.dataLayer || [];
        window.gtag = gtag;
        gtag('consent', 'default', {
            ad_storage: 'denied', ad_user_data: 'denied', ad_personalization: 'denied', analytics_storage: 'denied'
        });
        gtag('consent', 'update', {analytics_storage: 'granted'});
        gtag('set', {
            allow_google_signals: false, allow_ad_personalization_signals: false,
            cookie_domain: 'none', cookie_expires: duration, cookie_update: false,
            page_location: location.origin + location.pathname,
            page_referrer: document.referrer ? new URL(document.referrer).origin : ''
        });
        gtag('js', new Date());
        gtag('config', measurementId);
        const tag = document.createElement('script');
        tag.async = true;
        tag.referrerPolicy = 'no-referrer';
        tag.src = 'https://www.googletagmanager.com/gtag/js?id=' + measurementId;
        document.head.append(tag);
    }

    function stop() {
        window['ga-disable-' + measurementId] = true;
        for (const name of ['_ga', '_ga_' + measurementId.slice(2)]) {
            const expired = name + '=; Path=/; Max-Age=0; Secure; SameSite=Lax';
            document.cookie = expired;
            document.cookie = expired + '; Domain=' + location.hostname;
        }
        if (active) location.reload();
    }

    function choose(value) {
        choice = value;
        try {
            localStorage.setItem(storageKey, JSON.stringify({choice, expires: Date.now() + duration * 1000}));
        } catch { /* The choice still applies to this page. */ }
        panel.hidden = true;
        (openedFromSettings ? settings : document.querySelector('main'))?.focus({preventScroll: true});
        openedFromSettings = false;
        if (choice === 'allow') {
            window['ga-disable-' + measurementId] = false;
            start();
        } else stop();
    }

    allow.addEventListener('click', () => choose('allow'));
    decline.addEventListener('click', () => choose('decline'));
    settings.hidden = false;
    settings.addEventListener('click', () => {
        openedFromSettings = true;
        panel.hidden = false;
        (choice === 'allow' ? allow : decline).focus();
    });
    window.addEventListener('storage', event => {
        if (event.key !== storageKey && event.key !== null) return;
        choice = readChoice();
        panel.hidden = choice !== null;
        if (choice === 'allow') {
            window['ga-disable-' + measurementId] = false;
            start();
        } else stop();
    });
    document.addEventListener('click', event => {
        const link = event.target.closest?.('a[download]');
        if (active && choice === 'allow' && link?.origin === location.origin && link.closest('.platform-download')) {
            const filename = link.pathname.split('/').pop();
            gtag('event', 'file_download', {file_name: filename, file_extension: filename.split('.').slice(1).join('.')});
        }
    });
    panel.hidden = choice !== null;
    if (choice === 'allow') start();
})();
