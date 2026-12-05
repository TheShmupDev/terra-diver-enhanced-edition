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

let displayedQuery = location.search;
let pendingRequest;

async function switchEdition(url, pushHistory) {
    pendingRequest?.abort();
    if (url.search === displayedQuery) return;
    const request = new AbortController();
    pendingRequest = request;
    try {
        const response = await fetch(url, {signal: request.signal});
        if (!response.ok) throw new Error('Leaderboard unavailable');
        const page = new DOMParser().parseFromString(await response.text(), 'text/html');
        const next = page.querySelector('#rankings .edition-content');
        const links = page.querySelectorAll('#rankings .edition-tabs a');
        if (!next || links.length !== tabs.children.length) throw new Error('Missing leaderboard');
        if (request.signal.aborted) return;
        setupControls(next);
        board.querySelector('.edition-content').replaceWith(next);
        links.forEach((link, i) => {
            const tab = tabs.children[i];
            tab.href = link.href;
            tab.textContent = link.textContent;
            if (link.hasAttribute('aria-current')) tab.setAttribute('aria-current', 'page');
            else tab.removeAttribute('aria-current');
        });
        displayedQuery = url.search;
        if (pushHistory) history.pushState(null, '', url);
    } catch (error) {
        if (!request.signal.aborted) location.assign(url);
    }
}

tabs.addEventListener('click', event => {
    const tab = event.target.closest('a');
    if (!tab || event.button !== 0 || event.metaKey || event.altKey || event.shiftKey || event.ctrlKey) return;
    event.preventDefault();
    if (tab.hasAttribute('aria-current')) {
        pendingRequest?.abort();
        return;
    }
    switchEdition(new URL(tab.href), true);
});
window.addEventListener('popstate', () => switchEdition(new URL(location.href), false));
