function setupControls(content) {
    const difficulty = content.querySelector('.board-difficulty');
    if (difficulty) {
        difficulty.querySelector('button').hidden = true;
        for (const choice of difficulty.querySelectorAll('select')) {
            choice.addEventListener('change', () => difficulty.requestSubmit());
        }
    }

    const filterDialog = content.querySelector('#board-filter-dialog');
    if (typeof filterDialog.showModal === 'function') {
        const details = content.querySelector('#filter-options');
        const form = details.querySelector('form');
        const trigger = content.querySelector('#open-filters');
        filterDialog.append(form);
        details.remove();
        trigger.hidden = false;
        trigger.addEventListener('click', () => {
            form.reset();
            filterDialog.showModal();
            form.elements.ship.focus();
        });
        filterDialog.querySelector('header button').addEventListener('click', () => filterDialog.close());
    }

    for (const options of content.querySelectorAll('.run-options')) {
        const trigger = options.querySelector('summary');
        options.addEventListener('pointerenter', event => {
            if (event.pointerType === 'mouse') options.open = true;
        });
        options.addEventListener('pointerleave', event => {
            if (event.pointerType === 'mouse' && !trigger.matches(':focus-visible')) options.open = false;
        });
        trigger.addEventListener('focus', () => {
            if (trigger.matches(':focus-visible')) options.open = true;
        });
        trigger.addEventListener('blur', () => { options.open = false; });
    }
}

document.addEventListener('keydown', event => {
    if (event.key === 'Escape') {
        const open = document.querySelector('.run-options[open]');
        if (open) open.open = false;
    }
});
document.addEventListener('pointerdown', event => {
    const open = document.querySelector('.run-options[open]');
    if (open && !open.contains(event.target)) open.open = false;
});

function fitScoreTooltip() {
    const scoreTable = document.querySelector('.score-table-scroll');
    if (!scoreTable) return;
    const tip = scoreTable.querySelector('.run-options[open] [role="tooltip"]');
    scoreTable.style.minHeight = tip
        ? Math.ceil(tip.getBoundingClientRect().bottom - scoreTable.getBoundingClientRect().top) + 'px'
        : '';
}

const board = document.querySelector('#rankings .board');
board.addEventListener('click', event => {
    if (event.target.closest('.replay-watch')) board.querySelector('#watch-help').hidden = false;
});
const tabs = board.querySelector('.edition-tabs');
setupControls(board.querySelector('.edition-content'));
board.addEventListener('toggle', fitScoreTooltip, true);
window.addEventListener('resize', fitScoreTooltip);

const status = board.querySelector('.board-status');
let displayed = new URL(location.href);
let pending;

function sameBoard(a, b) {
    return a.pathname === b.pathname && a.search === b.search;
}

function setStatus(message, fallback) {
    status.classList.toggle('board-error', Boolean(fallback));
    status.textContent = message;
    if (fallback) {
        const link = document.createElement('a');
        link.href = fallback;
        link.textContent = 'Open these results directly';
        status.append(' ', link);
    }
}

const filterParams = ['ship', 'settings', 'verification'];

function copyParams(target, source, keys) {
    for (const key of keys) {
        target.delete(key);
        for (const value of source.getAll(key)) target.append(key, value);
    }
}

function formURL(form) {
    const params = new URLSearchParams(new FormData(form));
    const url = pending ? new URL(pending.url) : new URL(form.action);
    if (!pending) url.search = params.toString();
    else copyParams(url.searchParams, params, form.matches('.board-difficulty') ? ['difficulty'] : filterParams);
    url.searchParams.delete('page');
    return url;
}

function linkURL(link) {
    const next = new URL(link.href);
    if (!pending || link.matches('.board-page')) return next;
    const url = new URL(pending.url);
    if (link.matches('.score-mode-toggle a')) copyParams(url.searchParams, next.searchParams, ['scoring_fixes']);
    if (link.matches('.edition-tabs a')) copyParams(url.searchParams, next.searchParams, ['edition']);
    if (link.matches('.board-reset')) {
        for (const key of filterParams) url.searchParams.delete(key);
        if (link.hasAttribute('data-clear-difficulty')) url.searchParams.delete('difficulty');
    }
    url.searchParams.delete('page');
    return url;
}

async function switchBoard(url, pushHistory, focusSelector) {
    if (pending && sameBoard(pending.url, url)) return;
    pending?.request.abort();
    pending = null;
    board.querySelector('.board-results').removeAttribute('aria-busy');
    if (sameBoard(displayed, url)) {
        setStatus('');
        return;
    }

    const request = new AbortController();
    pending = {request, url};
    board.querySelector('.board-results').setAttribute('aria-busy', 'true');
    setStatus('Updating leaderboard.');
    try {
        const response = await fetch(url, {signal: request.signal});
        if (!response.ok) throw new Error('Leaderboard unavailable');
        const page = new DOMParser().parseFromString(await response.text(), 'text/html');
        const next = page.querySelector('#rankings .edition-content');
        const links = page.querySelectorAll('#rankings .edition-tabs a');
        if (!next?.querySelector('.board-results') || links.length !== tabs.children.length) {
            throw new Error('Missing leaderboard');
        }
        if (pending?.request !== request) return;

        const previous = board.querySelector('.edition-content');
        const active = document.activeElement;
        const shouldRestoreFocus = active === document.body || previous.contains(active) || tabs.contains(active);
        const help = next.querySelector('.scoring-help');
        if (help) help.open = previous.querySelector('.scoring-help')?.open ?? false;
        setupControls(next);
        previous.replaceWith(next);
        links.forEach((link, i) => {
            const tab = tabs.children[i];
            tab.setAttribute('href', link.getAttribute('href'));
            tab.textContent = link.textContent;
            if (link.hasAttribute('aria-current')) tab.setAttribute('aria-current', 'page');
            else tab.removeAttribute('aria-current');
        });

        displayed = url;
        if (pushHistory && !sameBoard(new URL(location.href), url)) history.pushState(null, '', url);
        if (focusSelector && shouldRestoreFocus) board.querySelector(focusSelector)?.focus({preventScroll: true});
        const rows = next.querySelectorAll('tbody tr').length;
        setStatus(rows ? rows + (rows === 1 ? ' score shown.' : ' scores shown.') :
            next.querySelector('.board-results h3')?.textContent || 'Leaderboard updated.');
    } catch {
        if (pending?.request !== request) return;
        if (pushHistory) setStatus('Could not update the leaderboard.', url.href);
        else location.reload();
    } finally {
        if (pending?.request === request) {
            pending = null;
            board.querySelector('.board-results').removeAttribute('aria-busy');
        }
    }
}

board.addEventListener('click', event => {
    const link = event.target.closest('.edition-tabs a, .score-mode-toggle a, .board-reset, .board-page');
    if (!link || event.button !== 0 || event.metaKey || event.altKey || event.shiftKey || event.ctrlKey) return;
    event.preventDefault();
    const dialog = link.closest('dialog');
    if (dialog?.open) dialog.close();
    const focus = link.closest('.score-mode-toggle') ? '.score-mode-toggle a[aria-current]' :
        link.closest('.edition-tabs') ? '.edition-tabs a[aria-current]' :
        link.matches('.board-reset') ? '#open-filters' : '.board-page';
    switchBoard(linkURL(link), true, focus);
});
board.addEventListener('submit', event => {
    const form = event.target.closest('.board-difficulty, .board-filters');
    if (!form) return;
    event.preventDefault();
    const dialog = form.closest('dialog');
    if (dialog?.open) dialog.close();
    switchBoard(formURL(form), true, form.matches('.board-difficulty') ? '.board-difficulty select' : '#open-filters');
});
window.addEventListener('popstate', () => switchBoard(new URL(location.href), false));
