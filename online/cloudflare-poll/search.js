const site = 'https://shmupdev.com';
export const gamePath = '/games/terra-diver-enhanced-edition';

function page(title, description, image, alt) {
    return {title, description, image, alt};
}

const pages = new Map([
    ['/', page('ShmupDev | Native arcade shmups for PC',
        'Play Terra Diver Enhanced Edition on Windows, Mac or Linux, watch high-score replays and vote for the next arcade shmup ShmupDev brings to PC.',
        'home', 'ShmupDev’s pixel ship beside a night-time battle in Terra Diver.')],
    [gamePath, page('Terra Diver Enhanced Edition – Download and setup | ShmupDev',
        'Play Raizing’s Soukyugurentai on Windows, Apple Silicon Mac or Linux. Download Terra Diver Enhanced Edition, practise boss fights and chase single-credit scores.',
        'terra-diver', 'Terra Diver Enhanced Edition logo beside an in-game fight with a large aircraft.')],
    ['/leaderboard', page('Terra Diver leaderboards – Scores and replays | ShmupDev',
        'See who leads Terra Diver on ST-V Arcade, Sega Saturn and Enhanced Edition. Filter single-credit scores by ship or difficulty and watch verified runs.',
        'leaderboard', 'Terra Diver leaderboards beside a replay of a night-time city battle.')],
    ['/poll', page('Vote for the next arcade shmup after Mars Matrix | ShmupDev',
        'Which shmup should come after Mars Matrix? Pick Battle Garegga, Armed Police Batrider, Border Down or Giga Wing, or check the community vote totals.',
        'poll', 'Vote for the next shmup, with the ShmupDev pixel ship.')],
    ['/share', page('Share a Terra Diver replay | ShmupDev',
        'Upload a Terra Diver recording from Enhanced Edition, ST-V Arcade or Sega Saturn. Submit a leaderboard score or get an unlisted link to share with friends.',
        'share', 'Share your Terra Diver run, illustrated with an in-game aircraft battle.')],
    ['/pilot', page('Your Terra Diver pilot account | ShmupDev',
        'Create a pilot or sign in with your passkey. Link your launcher to submit Terra Diver scores under the same name across your devices.',
        'pilot', 'Your pilot account, with the ShmupDev pixel ship.')],
    ['/privacy', page('Privacy, cookies and replay sharing | ShmupDev',
        'Find out what ShmupDev stores when you visit, vote or submit a score, who can see a shared replay and how to ask for your information to be removed.',
        'privacy', 'ShmupDev privacy and cookies, with the site’s pixel ship.')],
    ['/accessibility', page('Accessibility and help using ShmupDev',
        'Get help with a game download, poll or replay. Find keyboard navigation tips, request information in another format or report an accessibility issue.',
        'accessibility', 'Accessibility and feedback, with the ShmupDev pixel ship.')]
]);

const editions = new Map([['enhanced', 'Enhanced Edition'], ['stv', 'ST-V Arcade'], ['saturn', 'Sega Saturn']]);

// Only take details already shown on the public page. Account pages use fixed metadata.
async function publicDetails(response, selector) {
    const parts = [];
    await new HTMLRewriter().on(selector, {
        element() { parts.push(''); },
        text(chunk) { parts[parts.length - 1] += chunk.text; }
    }).transform(response.clone()).arrayBuffer();
    return parts.map(part => part.trim());
}

export async function metadata(url, response) {
    const path = url.pathname;
    const params = url.searchParams;
    const canonical = new URL(path, site);
    const shared = new URL(canonical);
    let entry = pages.get(path);
    let noindex = path === '/pilot';
    if (path === gamePath || path === '/leaderboard') {
        for (const key of ['edition', 'ship', 'difficulty', 'settings', 'verification', 'page']) {
            for (const value of params.getAll(key)) shared.searchParams.append(key, value);
        }
    }
    if (path === '/leaderboard') {
        const edition = params.get('edition');
        if (editions.has(edition) && edition !== 'enhanced') {
            const name = editions.get(edition);
            entry = {...entry, title: `Terra Diver ${name} leaderboard | ShmupDev`,
                description: `Explore Terra Diver single-credit scores for ${name}. Compare pilots and ships, filter by difficulty and watch verified runs in the launcher.`};
            canonical.searchParams.set('edition', edition);
        }
        // Filter combinations are useful share links but unsuitable search landing pages.
        noindex = ['ship', 'difficulty', 'verification', 'settings'].some(key => params.has(key));
    }
    if (/^\/pilots\/[0-9a-f]{32}$/.test(path)) {
        const [pilot] = await publicDetails(response, 'main > h1');
        entry = page(`${pilot} – Terra Diver score history | ShmupDev`,
            `Explore ${pilot}’s Terra Diver score history across editions. See ships, scores and leaderboard places, and open available replays.`,
            'score-history', 'Terra Diver pilot score history beside a fight with an enemy aircraft.');
    }
    if (path === '/leaderboard' || /^\/pilots\/[0-9a-f]{32}$/.test(path)) {
        const number = params.get('page');
        if (/^[1-9][0-9]{0,6}$/.test(number) && Number(number) > 1) {
            canonical.searchParams.set('page', number);
            shared.searchParams.set('page', number);
            entry = {...entry, title: entry.title.replace(' |', ` – Page ${number} |`)};
        }
    }
    if (/^\/r\/[0-9a-f]{32}$/.test(path)) {
        const paragraphs = await publicDetails(response, 'main .panel > p');
        const edition = paragraphs[0]?.split(' · ')[0] || 'Terra Diver';
        const score = paragraphs.find(p => / · [\d,]+ points · /.test(p));
        const verified = score && !score.endsWith(' · Unverified');
        const detail = paragraphs.find(p => /Checking playback|Playback could not be verified/.test(p));
        entry = page(verified ? `${score.split(' · ').slice(0, 2).join(' · ')} | Terra Diver replay` : 'Terra Diver replay | ShmupDev',
            verified ? `${score}. Watch this ${edition} run in Terra Diver or download the replay.` :
                `${paragraphs[0] || 'Terra Diver recording'}. ${detail || 'Open this shared run in the Terra Diver launcher or download the replay.'}`,
            'replay', 'A Terra Diver fighter dodges enemy fire above a city at night.');
        noindex = !verified;
    }
    if (!entry) return null;
    return {...entry, canonical: canonical.href, shared: shared.href, noindex};
}

function escape(value) {
    return value.replaceAll('&', '&amp;').replaceAll('"', '&quot;').replaceAll('<', '&lt;').replaceAll('>', '&gt;');
}

export function searchHead(path, meta) {
    const {title, description, alt} = meta;
    const image = `${site}/previews/${meta.image}.jpg`;
    const tags = [
        ['name', 'description', description],
        ['name', 'robots', meta.noindex ? 'noindex, follow' : 'max-image-preview:large'],
        ['property', 'og:type', 'website'], ['property', 'og:site_name', 'ShmupDev'],
        ['property', 'og:title', title], ['property', 'og:description', description],
        ['property', 'og:url', meta.shared], ['property', 'og:image', image],
        ['property', 'og:image:type', 'image/jpeg'], ['property', 'og:image:width', '1200'],
        ['property', 'og:image:height', '630'], ['property', 'og:image:alt', alt],
        ['name', 'twitter:card', 'summary_large_image'], ['name', 'twitter:title', title],
        ['name', 'twitter:description', description], ['name', 'twitter:image', image],
        ['name', 'twitter:image:alt', alt]
    ];
    const markup = tags.map(([attr, key, value]) => `<meta ${attr}="${key}" content="${escape(value)}">`).join('\n');
    const schema = path === '/' ? {'@type': 'WebSite', name: 'ShmupDev', url: site + '/'} :
        path === gamePath ? {'@type': 'VideoGame', name: 'Terra Diver Enhanced Edition', alternateName: 'Soukyugurentai',
            url: site + gamePath, image, description, gamePlatform: ['Windows', 'macOS', 'Linux'], genre: 'Shoot ’em up'} : null;
    return `<link rel="canonical" href="${escape(meta.canonical)}">\n${markup}` +
        (schema ? `\n<script type="application/ld+json">${JSON.stringify({'@context': 'https://schema.org', ...schema})}</script>` : '');
}

export function sitemap() {
    const urls = [...pages.keys()].filter(path => path !== '/pilot');
    urls.push('/leaderboard?edition=stv', '/leaderboard?edition=saturn');
    return '<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">' +
        urls.map(path => `\n  <url><loc>${site}${path}</loc></url>`).join('') + '\n</urlset>\n';
}
