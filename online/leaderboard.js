const filterDialog = document.getElementById('board-filter-dialog');
if (typeof filterDialog.showModal === 'function') {
    const details = document.getElementById('filter-options');
    const form = details.querySelector('form');
    const trigger = document.getElementById('open-filters');
    filterDialog.append(form);
    details.remove();
    trigger.hidden = false;
    trigger.addEventListener('click', () => {
        form.reset();
        filterDialog.showModal();
        form.elements.edition.focus();
    });
    filterDialog.querySelector('header button').addEventListener('click', () => filterDialog.close());
}

for (const options of document.querySelectorAll('.run-options')) {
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
