import { DurableObject } from 'cloudflare:workers';
import client from './poll.client.txt';
import siteStyle from '../style.css';
import privacyNotice from '../privacy.html';
import homeEthos from '../home-ethos.html';
import gameHeading from '../terra-diver-heading.html';
import gameLogo from '../assets/terra-diver-logo.png';
import gameGuide from '../terra-diver-guide.html';
import japaneseGuide from '../terra-diver-ja.html';
import leaderboardCss from '../assets/leaderboard-options.css';
import howToPlay from '../terra-diver-how-to-play.html';
import gameFeatures from '../features.html';
import rankHud from '../assets/terra-diver-rank-hud.png';
import rankStyle from '../assets/rank-hud.css';
import platformDownload from '../terra-diver-download.html';
import platformScript from '../assets/terra-diver-download.js';
import releaseStory from '../terra-diver-release.html';
import releaseStyle from '../assets/terra-diver-release.css';
import {gamePath, metadata, searchHead, sitemap} from './search.js';

const oldGamePath = '/games/terra-diver';
const path = '/polls/after-mars-matrix/vote';
const script = '/polls/check.js';
const cookieName = '__Host-shmup-voter';
const games = new Map([
    ['battle-garegga', 'Battle Garegga'], ['armed-police-batrider', 'Armed Police Batrider'],
    ['border-down', 'Border Down'], ['giga-wing', 'Giga Wing']
]);
const challengeHost = 'https://challenges.cloudflare.com';

function cookie(request, name) {
    const value = (request.headers.get('Cookie') || '').split(';').map(part => part.trim())
        .find(part => part.startsWith(name + '='));
    return value?.slice(name.length + 1) || '';
}

async function digest(text) {
    const bytes = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(text));
    return Array.from(new Uint8Array(bytes), byte => byte.toString(16).padStart(2, '0')).join('');
}

export class BallotBox extends DurableObject {
    constructor(ctx, env) {
        super(ctx, env);
        this.sql = ctx.storage.sql;
        this.sql.exec('CREATE TABLE IF NOT EXISTS votes (voter TEXT PRIMARY KEY, choice TEXT NOT NULL)');
        this.sql.exec('CREATE TABLE IF NOT EXISTS opening (choice TEXT PRIMARY KEY, remaining INTEGER NOT NULL)');
        this.sql.exec('CREATE TABLE IF NOT EXISTS used (proof TEXT PRIMARY KEY, expires INTEGER NOT NULL)');
        for (const game of games.keys()) {
            this.sql.exec('INSERT OR IGNORE INTO opening VALUES (?, ?)', game, env.OPENING_TOTALS[game]);
        }
    }

    submit(choice, voter, previous, proof) {
        return this.ctx.storage.transactionSync(() => {
            if (proof) {
                const now = Date.now();
                this.sql.exec('DELETE FROM used WHERE expires <= ?', now);
                const claim = this.sql.exec('INSERT OR IGNORE INTO used VALUES (?, ?)', proof, now + 360000);
                if (!claim.rowsWritten) return null;
            }
            if (choice !== 'results') {
                const existing = this.sql.exec('SELECT choice FROM votes WHERE voter=?', voter).toArray();
                if (!existing.length && games.has(previous)) {
                    this.sql.exec('UPDATE opening SET remaining=remaining-1 WHERE choice=? AND remaining>0', previous);
                }
                this.sql.exec('INSERT INTO votes VALUES (?,?) ON CONFLICT(voter) DO UPDATE SET choice=excluded.choice',
                    voter, choice);
            }
            return this.sql.exec('SELECT opening.choice, remaining+count(voter) AS count FROM opening LEFT JOIN votes ON votes.choice=opening.choice GROUP BY opening.choice').toArray();
        });
    }

    selection(voter) {
        return this.sql.exec('SELECT choice FROM votes WHERE voter=?', voter).toArray()[0]?.choice || '';
    }
}

function ballot(env, selected) {
    const checking = env.POLL_BOT_CHECK !== 'off';
    const options = Array.from(games, ([id, name]) =>
        `<button name="choice" value="${id}" aria-pressed="${id === selected}"><span class="choice-title">${name}${id === selected ? ' <small>Your vote</small>' : ''}</span></button>`).join('');
    return `<h2 class="bar" id="poll-title">Vote for the next native recomp</h2><div class="panel">
<p>We’re working on Mars Matrix now. Vote for the shmup you’d like us to recompile after it.</p>
<form method="post" action="${path}" ${checking ? `data-poll-key="${env.TURNSTILE_SITE_KEY}"` : ''}>
<p>Voting saves a cookie so you can change your choice. <a href="/privacy#voting">How voting works</a></p>
<div class="choices">${options}</div><p><button name="choice" value="results">Just show me results</button></p>
${checking ? '<div class="poll-check"></div><input type="hidden" name="proof"><output aria-live="polite"></output><noscript>Enable JavaScript for the poll’s browser check.</noscript>' : ''}
</form></div>${checking ? `<script src="${script}" defer></script>` : ''}`;
}

function results(rows, selected, voted) {
    const counts = new Map(rows.map(row => [row.choice, row.count]));
    const total = rows.reduce((sum, row) => sum + row.count, 0);
    const lines = Array.from(games, ([id, name]) => `<tr><th scope="row">${name}${id === selected ? ' · Your vote' : ''}</th><td>${counts.get(id)}</td></tr>`).join('');
    return `<h2 class="bar" id="poll-title">Poll results</h2><div class="panel">${voted ? '<p>Your vote has been saved.</p>' : ''}
<table><caption>Next shmup after Mars Matrix</caption><thead><tr><th>Game</th><th>Votes</th></tr></thead><tbody>${lines}</tbody></table>
<p>${total} total ${total === 1 ? 'vote' : 'votes'}</p><a href="/#vote">${selected ? 'Change your vote' : 'Back to voting'}</a></div>`;
}

function page(response, content, checking) {
    const copy = new Response(response.body, response);
    copy.headers.set('Cache-Control', 'private, no-store');
    if (checking) {
        const policy = copy.headers.get('Content-Security-Policy');
        if (policy) copy.headers.set('Content-Security-Policy', policy.replace("script-src 'self'", "script-src 'self' " + challengeHost) + '; frame-src ' + challengeHost);
    }
    return new HTMLRewriter().on('#vote', {element(el) { el.setInnerContent(content, {html:true}); }}).transform(copy);
}

async function verify(env, token) {
    const response = await fetch(challengeHost + '/turnstile/v0/siteverify', {
        method: 'POST', body: new URLSearchParams({secret:env.TURNSTILE_SECRET, response:token}),
        signal: AbortSignal.timeout(6000)
    });
    if (!response.ok) throw new Error('Verification service unavailable');
    const data = await response.json();
    return data.success === true && data.action === 'community_poll' && data.hostname === 'shmupdev.com';
}

function failure(status, message) {
    return new Response(`<!doctype html><html lang="en"><meta name="viewport" content="width=device-width, initial-scale=1"><title>Community poll · ShmupDev</title><link rel="stylesheet" href="/style.css"><main><h1>Community poll</h1><p>${message}</p><a href="/#vote">Return to the poll</a></main></html>`,
        {status, headers:{'Content-Type':'text/html; charset=utf-8','Cache-Control':'no-store'}});
}

async function legacySelection(response) {
    let selected = '';
    await new HTMLRewriter().on('#vote button[aria-pressed="true"]', {element(el) {
        const id = el.getAttribute('value');
        if (games.has(id)) selected = id;
    }}).transform(response).arrayBuffer();
    return selected;
}

const pollWorker = {
    async fetch(request, env) {
        const url = new URL(request.url);
        const retired = /^\/downloads\/v0\.4\.(\d+)(?:\/|$)/.exec(url.pathname);
        if (retired && +retired[1] >= 2 && +retired[1] <= 28 && +retired[1] !== 9) {
            return new Response(request.method === 'HEAD' ? null :
                'This installer was withdrawn. Get the current release at https://shmupdev.com/games/terra-diver-enhanced-edition#setup', {
                status: 410, headers: {'Content-Type': 'text/plain; charset=utf-8', 'Cache-Control': 'no-store'}
            });
        }
        if (url.pathname === '/ja/terra-diver' || url.pathname === '/ja/terra-diver/') {
            if (!['GET', 'HEAD'].includes(request.method)) return new Response(null, {status: 405, headers: {Allow: 'GET, HEAD'}});
            if (!url.pathname.endsWith('/')) return Response.redirect(new URL('/ja/terra-diver/', url), 308);
            return new Response(request.method === 'HEAD' ? null : japaneseGuide, {
                headers: {'Content-Type': 'text/html; charset=utf-8', 'Content-Language': 'ja', 'Cache-Control': 'no-cache'}
            });
        }
        const releaseFile = /^\/downloads\/(?:(v\d+\.\d+\.\d+)\/)?(Terra-Diver-Enhanced-Edition(?:\.zip|-Mac-Apple-Silicon\.dmg|-Windows-x64\.exe|-Linux-x64\.(?:deb|tar\.gz)))$/.exec(url.pathname);
        const legacyZip = url.pathname === '/downloads/Terra-Diver-Playtest-Kit.zip';
        if ((releaseFile || legacyZip) && ['GET', 'HEAD'].includes(request.method)) {
            if (releaseFile?.[1]) {
                // Keep pre-publication misses out of the cache used for published packages.
                const asset = new URL(url);
                asset.search = '?published=1';
                return fetch(new Request(asset, request), {cf: {cacheTtlByStatus: {'404': -1}}});
            }
            const filename = releaseFile?.[2] ?? 'Terra-Diver-Enhanced-Edition.zip';
            const manifest = await fetch(new URL('/downloads/terra-diver-updates.txt', url), {cache: 'no-store'});
            const version = manifest.ok && (await manifest.text()).split('\n', 1)[0].trim();
            if (!version || !/^\d+\.\d+\.\d+$/.test(version)) {
                if (filename.endsWith('.zip')) return fetch(request);
                return new Response('The current installer is temporarily unavailable. Please try again shortly.', {
                    status: 503, headers: {'Cache-Control': 'no-store', 'Retry-After': '60'}
                });
            }
            const target = new URL(`/downloads/v${version}/${filename}`, url);
            return new Response(null, {status: 307, headers: {Location: target.href, 'Cache-Control': 'no-store'}});
        }
        if (url.pathname === '/assets/leaderboard-options.css' && ['GET', 'HEAD'].includes(request.method)) {
            return new Response(request.method === 'HEAD' ? null : leaderboardCss, {
                headers: {'Content-Type': 'text/css; charset=utf-8', 'Cache-Control': 'no-cache'}
            });
        }
        if (url.pathname === '/style.css' && ['GET', 'HEAD'].includes(request.method)) {
            return new Response(request.method === 'HEAD' ? null : siteStyle, {
                headers: {'Content-Type': 'text/css; charset=utf-8', 'Cache-Control': 'no-cache'}
            });
        }
        if (url.pathname === '/assets/terra-diver-rank-hud.png' || url.pathname === '/assets/terra-diver-logo.png') {
            const image = url.pathname === '/assets/terra-diver-logo.png' ? gameLogo : rankHud;
            return new Response(request.method === 'HEAD' ? null : image, {headers: {'Content-Type': 'image/png'}});
        }
        if (url.pathname === '/assets/rank-hud.css') {
            return new Response(request.method === 'HEAD' ? null : rankStyle, {headers: {'Content-Type': 'text/css'}});
        }
        if (url.pathname === '/assets/terra-diver-download.js') {
            return new Response(request.method === 'HEAD' ? null : platformScript, {headers: {'Content-Type': 'text/javascript'}});
        }
        if (url.pathname === '/assets/terra-diver-release.css') {
            return new Response(request.method === 'HEAD' ? null : releaseStyle, {headers: {'Content-Type': 'text/css'}});
        }
        if (url.pathname === script) return new Response(client, {headers:{'Content-Type':'text/javascript'}});
        const isVote = url.pathname === path || url.pathname === path + '/confirm';
        if (!isVote && !['/', '/poll', '/privacy'].includes(url.pathname)) return fetch(request);
        if (url.pathname === '/privacy' && request.method === 'GET') {
            const origin = await fetch(request);
            if (!origin.ok || !origin.headers.get('Content-Type')?.startsWith('text/html')) return origin;
            const updated = new HTMLRewriter().on('main', {element(el) {
                el.setInnerContent('<h1>Privacy and cookies</h1>' + privacyNotice, {html: true});
            }}).transform(origin);
            return new HTMLRewriter().on('#voting', {element(el) {
                el.setInnerContent('<h2>When you use the poll</h2><p>Cloudflare operates the poll and checks your browser when you vote or view the results. Viewing results leaves your ballot unchanged. Voting sets a first-party cookie called <code>__Host-shmup-voter</code> for up to one year. Cloudflare stores a pseudonymous ballot identifier and choice so you can update your vote. A returning browser can also use its earlier voting cookie to carry its vote forward. Only totals are public.</p><p>We rely on our legitimate interest in preventing automated voting and keeping the poll fair. We need individual ballots while the poll is open and any disputed count is checked. Clearing your voting cookies removes your ability to edit your existing ballot.</p>',{html:true});
            }}).transform(updated);
        }
        if (isVote && request.method !== 'POST') return failure(405, 'Use the ballot to vote or see results.');
        if (!isVote && !['GET','HEAD'].includes(request.method)) return failure(405, 'Open the poll to continue.');
        if (!isVote && request.method === 'HEAD') return fetch(request);
        const box = env.BALLOTS.getByName('after-mars-matrix');
        const old = cookie(request, '__Host-shmup-ballot');
        const legacy = /^[a-f0-9]{32}\.[a-f0-9]{64}$/.test(old);
        const current = cookie(request, cookieName);
        const voter = legacy ? await digest(old) : (/^[a-f0-9-]{36}$/.test(current) ? await digest(current) : '');
        if (!isVote) {
            const origin = await fetch(request);
            if (!origin.ok || !origin.headers.get('Content-Type')?.includes('text/html')) return origin;
            const selected = voter ? await box.selection(voter) : '';
            return page(origin, ballot(env, selected || (legacy ? await legacySelection(origin.clone()) : '')), env.POLL_BOT_CHECK !== 'off');
        }
        const originHeader = request.headers.get('Origin');
        const fetchSite = request.headers.get('Sec-Fetch-Site');
        const sameOrigin = originHeader === url.origin || ((!originHeader || originHeader === 'null') && fetchSite === 'same-origin');
        if (!sameOrigin || fetchSite === 'cross-site') return failure(403, 'Open the poll on ShmupDev to continue.');
        if (request.headers.get('Content-Type')?.split(';')[0] !== 'application/x-www-form-urlencoded') return failure(415, 'Use the poll form to continue.');
        const length = Number(request.headers.get('Content-Length'));
        if (!(length > 0 && length <= 8192)) return failure(400, 'Choose a poll option and try again.');
        const form = new URLSearchParams(await request.text());
        const choice = form.get('choice');
        if ((!games.has(choice) && choice !== 'results') || form.getAll('choice').length !== 1) return failure(400, 'Choose a poll option.');
        const token = form.get('proof') || '';
        const checking = env.POLL_BOT_CHECK !== 'off';
        if (checking && (!token || token.length > 2048)) return failure(403, 'Complete the browser check and try again.');
        if (choice !== 'results' && !voter) {
            if (url.pathname.endsWith('/confirm')) return failure(403, 'Allow voting cookies and try again.');
            return new Response(null, {status:307,headers:{Location:path + '/confirm','Cache-Control':'no-store',
                'Set-Cookie':cookieName + '=' + crypto.randomUUID() + '; Path=/; Max-Age=31536000; HttpOnly; Secure; SameSite=Lax'}});
        }
        try {
            if (checking && !await verify(env, token)) return failure(403, 'The browser check expired or was unsuccessful. Please try again.');
            const origin = await fetch(new Request(url.origin + '/poll', {headers: legacy ? {Cookie:'__Host-shmup-ballot=' + old} : {}}));
            if (!origin.ok) return failure(503, 'The poll is temporarily unavailable. Please try again.');
            const previous = legacy ? await legacySelection(origin.clone()) : '';
            const selected = choice === 'results' ? (voter && await box.selection(voter)) || previous : choice;
            const rows = await box.submit(choice, voter, previous, checking ? await digest(token) : '');
            if (!rows) return failure(403, 'This browser check has already been used. Please try again.');
            return page(origin, results(rows, selected, choice !== 'results'), false);
        } catch {
            return failure(503, 'The poll could not complete your request. Please try again.');
        }
    }
};

export default {
    async fetch(request, env) {
        const url = new URL(request.url);
        const pathname = url.pathname;
        const game = pathname === gamePath;
        if (pathname === '/sitemap.xml' && ['GET', 'HEAD'].includes(request.method)) {
            return new Response(request.method === 'HEAD' ? null : sitemap(), {
                headers: {'Content-Type': 'application/xml; charset=utf-8'}
            });
        }
        if (pathname === oldGamePath) {
            url.pathname = gamePath;
            return Response.redirect(url.href, 308);
        }
        if (pathname === "/ja/terra-diver" || pathname === "/ja/terra-diver/") return pollWorker.fetch(request, env);
        let response = await pollWorker.fetch(request, env);
        // Older replay service installations still serve the game at its original path.
        if (game && response.status === 404 && ['GET', 'HEAD'].includes(request.method)) {
            url.pathname = oldGamePath;
            response = await fetch(new Request(url, request));
        }
        const location = response.headers.get('Location');
        if (location && response.status >= 300 && response.status < 400) {
            const target = new URL(location, url);
            if (target.origin === url.origin && target.pathname === oldGamePath) {
                target.pathname = gamePath;
                response = new Response(response.body, response);
                response.headers.set('Location', target.href);
            }
        }
        if (!response.body || !response.headers.get('Content-Type')?.startsWith('text/html')) return response;
        const home = pathname === '/';
        const gameTitle = 'Terra Diver Enhanced Edition';
        const setText = value => ({element(el) { el.setInnerContent(value); }});
        const replaceHtml = value => ({element(el) { el.replace(value, {html: true}); }});
        const meta = response.ok && request.method === 'GET' ? await metadata(new URL(request.url), response) : null;
        const rewriter = new HTMLRewriter()
            .on('head', {element(head) {
                const icons = '<link rel="icon" type="image/png" sizes="96x96" href="/favicon-96.png">' +
                    '<link rel="apple-touch-icon" sizes="180x180" href="/apple-touch-icon.png">';
                head.append(icons + (meta ? searchHead(pathname, meta) : ''), {html: true});
            }})
            .on('header.mast .site-name', {element(el) { el.setInnerContent('ShmupDev'); }})
            .on('header.mast nav a[href="/"]', {element(el) { el.setInnerContent('Home'); }})
            .on(`header.mast nav a[href="${oldGamePath}"], header.mast nav a[href="${gamePath}"]`, setText(gameTitle))
            .on(`a[href="${oldGamePath}"], a[href^="${oldGamePath}?"], a[href^="${oldGamePath}#"]`, {element(el) {
                el.setAttribute('href', gamePath + el.getAttribute('href').slice(oldGamePath.length));
            }})
            .on('header.mast nav a[href="/poll"]', {element(el) { el.remove(); }});
        if (meta) rewriter.on('head > title', setText(meta.title));
        if (meta && ['/', gamePath, '/leaderboard', '/poll', '/privacy', '/accessibility'].includes(pathname)) {
            const banner = '<section id="analytics-choice" aria-labelledby="analytics-heading" hidden>' +
                '<h2 id="analytics-heading">Website analytics</h2><p>May we use Google Analytics to count visits and game download clicks? ' +
                '<a href="/privacy#analytics">How we use analytics</a></p>' +
                '<button type="button" data-choice="allow">Allow analytics</button> ' +
                '<button type="button" data-choice="decline">Decline analytics</button></section>';
            rewriter.on('header.mast', {element(el) { el.after(banner, {html: true}); }})
                .on('footer nav', {element(el) {
                    el.append(' <button id="analytics-settings" type="button" hidden>Analytics settings</button>', {html: true});
                }})
                .on('head', {element(el) { el.append('<script defer src="/site-analytics.js"></script>', {html: true}); }});
            response = new Response(response.body, response);
            const policy = response.headers.get('Content-Security-Policy');
            if (policy) response.headers.set('Content-Security-Policy', policy
                .replace("script-src 'self'", "script-src 'self' https://www.googletagmanager.com")
                .replace("connect-src 'self'", "connect-src 'self' https://*.google-analytics.com https://*.analytics.google.com https://www.googletagmanager.com")
                .replace("img-src 'self'", "img-src 'self' https://*.google-analytics.com https://www.googletagmanager.com"));
        }
        if (home) {
            rewriter.on('article#terra-diver-rankings, article#terra-diver-release', replaceHtml(releaseStory.replace('<!-- platform-download -->', platformDownload)))
                .on('section#ethos', replaceHtml(homeEthos))
                .on('main > h1', {element(el) { el.setInnerContent('ShmupDev'); }})
                .on('article#next-recomp', {element(el) { el.remove(); }});
        }
        if (game || pathname === '/leaderboard') {
            rewriter.on('#rankings .score-table-scroll', {element(el) {
                el.setAttribute('tabindex','0');
                el.setAttribute('role','region');
                el.setAttribute('aria-label','Scrollable leaderboard scores');
            }})
            .on('link[href^="/assets/leaderboard-options.css"]', {element(el) {
                el.setAttribute('href', '/assets/leaderboard-options.css?v=8');
            }});
        }
        if (pathname === '/leaderboard') {
            rewriter.on('main > h1', setText(gameTitle + ' leaderboard'));
        }
        if (game) {
            rewriter.on('main > h1', replaceHtml(gameHeading.trim()))
                .on('section#setup', replaceHtml(gameGuide.replace('<!-- platform-download -->', platformDownload)))
                .on('section#faq', {element(el) { el.remove(); }})
                .on('section#features', replaceHtml(gameFeatures))
                .on('section#how-to-play', replaceHtml(howToPlay));
        }
        if (game || pathname === '/leaderboard') {
            let html = await response.text();
            if (game) {
                // Older origins include the sample as an unlabelled section.
                html = html.replace(/<section>\s*<h2 class="bar">Sample replay<\/h2>[\s\S]*?<\/section>/, '');
            }
            // Keep the desktop Stage column. On mobile show its value under Score.
            // This also handles older replay origins that don't emit .stage-mobile.
            html = html.replace(/(<td class="stage">(\d+)<\/td>\s*<td class="points">(?:[\d,]|<wbr\s*\/?>)+)(<\/td>)/g,
                '$1<small class="stage-mobile">Stage $2</small>$3');
            const page = new Response(html, response);
            page.headers.delete('Content-Length');
            return rewriter.transform(page);
        }
        return rewriter.transform(response);
    }
};
